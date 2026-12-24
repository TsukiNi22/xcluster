#!/usr/bin/env python3
# Only the user's own queued prompts come back to the prompt line: one queued by the global session or another session stays in its place (↑ and
# Esc pass over it, its line says who sent it), F8 and a click still send it; [sessions] queue_protect = false: every one comes back. Kept over a
# restart: who sent a prompt is stored with it, never read from its text.
# Usage: tests/session/queue_protect.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Queued prompts of others never taken back from the prompt line."""
import fcntl
import json
import os
import pty
import select
import signal
import struct
import termios
import time

import pyte

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import BIN, Core, check, finish

c = Core("queue-protect", '[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[sessions]\nqueue_given = "end"\n[commands]\nclaude = "{AGENT}"\n',
         "fake_claude_ask.py")

class Term:
    def __init__(self) -> None:
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], dict(c.env, TERM="xterm-256color"))
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 50, 180, 0, 0))
        self.screen = pyte.Screen(180, 50)
        self.stream = pyte.ByteStream(self.screen)

    def pump(self, sec: float) -> None:
        end = time.time() + sec
        while time.time() < end:
            if select.select([self.fd], [], [], 0.05)[0]:
                try:
                    self.stream.feed(os.read(self.fd, 65536))
                except OSError:
                    return

    def text(self) -> str:
        return "\n".join(line.rstrip() for line in self.screen.display)

    def send(self, data: bytes, wait: float = 1.0) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def shows(self, what: str, sec: float = 10) -> bool:
        end = time.time() + sec
        while what not in self.text() and time.time() < end:
            self.pump(0.2)
        return what in self.text()

    def line(self, what: str) -> str:
        return next((line for line in self.text().splitlines() if "queued:" in line and what in line), "")

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
            os.waitpid(self.pid, 0)
        except OSError:
            pass

def queue(sid: str) -> list:
    return c.listed(sid).get("queue_from", [])

def send(sid: str, text: str, **more: str) -> None:
    c.ask({"cmd": "send", "session": sid, "text": text, **more})

def taken(sid: str) -> str:
    return (c.ask({"cmd": "unqueue", "session": sid}).get("data") or {}).get("text", "")

def running(sid: str, text: str) -> None:
    send(sid, text)
    c.wait(lambda: c.listed(sid).get("state") == "working" and any(text in p for p in c.prompts()), 20)

def mixed(sid: str, other: str, n: str) -> None:
    send(sid, f"mine-{n}a")
    send(sid, f"global-{n}", origin="mcp")
    send(sid, f"mine-{n}b")
    send(sid, f"other-{n}", origin="cli", caller=other)

def position(what: str) -> int:
    return next((i for i, p in enumerate(c.prompts()) if what in p), -1)

def release(sid: str) -> None:
    # the turn that never ends, cut: its queue goes on, to the end
    c.ask({"cmd": "interrupt", "session": sid})
    c.wait(lambda: c.listed(sid).get("state") == "idle" and c.listed(sid).get("queued") == 0, 40)

c.start("--no-global", "--restore")
term = None
try:
    sid = c.spawn("target")
    other = c.spawn("other")
    c.wait(lambda: c.listed(sid).get("state") == "idle" and c.listed(other).get("state") == "idle", 20)
    THEIRS = ["", "from the global session", "", "from another session"]

    # ---- on (default): the terminal, ↑ then Esc, then F8
    running(sid, "swallow me 1")
    mixed(sid, other, "1")
    check("who sent each, "" for the user's", c.wait(lambda: queue(sid) == THEIRS, 10), str(queue(sid)))
    term = Term()
    term.shows("A few questions first", 10)
    term.send(b"n", 1.5)  # no map of this computer: the question asked at start answered
    for _ in range(4):
        if term.shows("mine-1a", 5):
            break
        term.send(b"\x1bn", 1)  # Alt+N: the next session
    check("a line of the user's: Esc: edit", "Esc: edit" in term.line("mine-1a") and "send it now" in term.line("mine-1a"), term.text()[-1500:])
    check("a line of another: who sent it, no edit", "from the global session" in term.line("global-1") and "Esc: edit" not in term.line("global-1")
          and "send it now" in term.line("global-1"), term.line("global-1"))
    check("another session's too", "from another session" in term.line("other-1"), term.line("other-1"))
    term.send(b"\x1b[A", 1.5)
    check("↑: the last one of the user's, over another's", c.wait(lambda: queue(sid) == ["", "from the global session", "from another session"], 5)
          and not term.line("mine-1b"), str(queue(sid)) + term.text()[-600:])
    term.send(b"\x1b", 1.5)
    check("Esc: the previous one of the user's", c.wait(lambda: queue(sid) == ["from the global session", "from another session"], 5), str(queue(sid)))
    term.send(b"\x15", 0.5)
    term.send(b"\x1b", 1.5)
    check("Esc with only others' queued: as with none (the turn's own prompt asked), nothing taken", term.shows("Esc again", 5) and len(queue(sid)) == 2,
          str(queue(sid)) + term.text()[-600:])
    term.send(b"\x1b[19~", 1)  # F8
    check("F8 sends the first, one of another's", c.wait(lambda: position("global-1") >= 0, 25), str(c.prompts()[-4:]))
    check("     the others in their order", c.wait(lambda: position("other-1") > position("global-1"), 25), str(c.prompts()[-4:]))
    term.kill()
    term = None
    c.wait(lambda: c.listed(sid).get("state") == "idle", 30)

    # ---- a click on a line: that one first, the others in their order
    running(sid, "swallow me 2")
    mixed(sid, other, "2")
    c.wait(lambda: queue(sid) == THEIRS, 10)
    c.ask({"cmd": "send_next", "session": sid, "at": 3})
    check("that one sent first", c.wait(lambda: position("other-2") >= 0, 25), str(c.prompts()[-4:]))
    check("     then the others, in their order", c.wait(lambda: position("mine-2b") >= 0, 30)
          and position("other-2") < position("mine-2a") < position("global-2") < position("mine-2b"), str(c.prompts()[-6:]))
    c.wait(lambda: c.listed(sid).get("state") == "idle", 30)

    # ---- off: every one comes back
    running(sid, "swallow me 3")
    send(sid, "global-3", origin="mcp")
    c.wait(lambda: queue(sid) == ["from the global session"], 10)
    check("protected: not taken", taken(sid) == "", str(queue(sid)))
    c.ask({"cmd": "settings_set", "section": "sessions", "key": "queue_protect", "value": "false"})
    check("off: its line as the user's", c.wait(lambda: queue(sid) == [""], 15), str(queue(sid)))
    check("     taken back", taken(sid) == "global-3")
    c.ask({"cmd": "settings_set", "section": "sessions", "key": "queue_protect", "value": "true"})
    time.sleep(1.5)
    release(sid)

    # ---- kept over a restart
    running(sid, "swallow me 4")
    send(sid, "swallow me 5")
    send(sid, "mine-6")
    send(sid, "global-6", origin="mcp")
    c.wait(lambda: queue(sid) == ["", "", "from the global session"], 10)
    c.stop()
    c.start("--no-global", "--restore")
    check("a restart: the queue back, who sent each kept", c.wait(lambda: queue(sid) == ["", "from the global session"], 40), str(queue(sid))
          + json.dumps(c.listed(sid))[:300] + str(c.prompts()[-4:]))
    check("     the user's taken back, over the other's", taken(sid) == "mine-6", str(queue(sid)))
    check("     the other's still not", taken(sid) == "" and queue(sid) == ["from the global session"], str(queue(sid)))
finally:
    if term is not None:
        term.kill()
    c.clean()
finish()
