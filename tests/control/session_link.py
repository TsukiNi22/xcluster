#!/usr/bin/env python3
# The ::name references of the transcript in the terminal (a prompt, an answer) that point at a session are links: the card of the session under
# the mouse (name, id, state, folder...), a click shows it; a closed one: a first click tells it, a second one restores it; an unknown name: no link.
# Usage: tests/control/session_link.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""A ::name of the transcript: its card on hover, a click shows / restores the session."""
import fcntl
import json
import os
import pty
import select
import signal
import socket
import struct
import sys
import tempfile
import termios
import time

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-sessionlink-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", FAKE_CLAUDE_REPLY="\n".join(["filler " * 11] * 18 + ["handed to ::beta, see ::nobody"]),
           XDG_CACHE_HOME=f"{T}/cache", FAKE_CLAUDE_LOG=f"{T}/fake.log", TERM="xterm-256color")
failed = False
ROWS = 40

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(10)
    s.connect(f"{T}/sock")
    s.sendall((json.dumps(request) + "\n").encode())
    data = b""
    while not data.endswith(b"\n"):
        chunk = s.recv(1 << 20)
        if not chunk:
            break
        data += chunk
    s.close()
    return json.loads(data)

class Term:
    def __init__(self) -> None:
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], ENV)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, 160, 0, 0))
        self.screen = pyte.Screen(160, ROWS)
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

    def send(self, data: bytes, wait: float = 0.5) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

for folder in ("cfg", "data", "run", "cache", "work"):
    os.makedirs(f"{T}/{folder}")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n'
                 f'[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n')

def find(words: str) -> tuple:
    # the cell (x, y) where words start on the screen (a wide character: two cells), (-1, -1): not there
    for y in range(ROWS):
        row = term.screen.buffer[y]
        cols = [x for x in range(160) if row[x].data != ""]
        line = "".join(row[x].data[:1] for x in cols)
        if words in line:
            return cols[line.index(words)], y
    return -1, -1

def click(at: tuple) -> None:
    term.send(("\x1b[<0;%d;%dM\x1b[<0;%d;%dm" % (at[0] + 2, at[1] + 1, at[0] + 2, at[1] + 1)).encode(), 1.0)

term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():  # the popup of the start (restore / map this computer): no
        term.send(b"n", 1.5)
    ids = {name: ask({"cmd": "spawn", "cwd": f"{T}/work", "name": name})["data"]["id"] for name in ("beta", "gamma")}
    ask({"cmd": "close", "session": ids["gamma"]})
    ids["alpha"] = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "alpha"})["data"]["id"]  # the last one made: shown
    term.pump(2)
    term.send(b"tell ::Gamma and ::" + ids["beta"].encode() + b".", 0.5)
    term.send(b"\r", 3)
    shown = term.text()
    at = find("::beta (" + ids["beta"] + ").")  # a ::id written: shown with the name of its session
    check("the prompt and the answer drawn", at[0] >= 0 and "handed to ::beta" in shown, shown[-1500:])
    check("a ::id of an open session: underlined", term.screen.buffer[at[1]][at[0] + 2].underscore, str(term.screen.buffer[at[1]][at[0] + 2]))
    check("its (id) after it: in the same link", all(term.screen.buffer[at[1]][at[0] + k].underscore for k in range(len("::beta (" + ids["beta"] + ")"))),
          "".join("_" if term.screen.buffer[at[1]][at[0] + k].underscore else "." for k in range(20)))
    check("the dot after it: not in the link", not term.screen.buffer[at[1]][at[0] + len("::beta (" + ids["beta"] + ")")].underscore)
    nobody = find("::nobody")
    check("an unknown ::name: no link", not term.screen.buffer[nobody[1]][nobody[0] + 2].underscore, str(term.screen.buffer[nobody[1]][nobody[0] + 2]))
    term.send(("\x1b[<35;%d;%dM" % (at[0] + 3, at[1] + 1)).encode(), 1.0)  # the mouse over it, no button
    check("the mouse on it: the card of the session", "beta (" + ids["beta"] + ") · idle" in term.text(), term.text()[-1800:])
    # the card over the transcript: its short lines cleared to its border (no text of the transcript behind it, "... ago %s jsonl |")
    head = [line for line in term.text().split("\n") if "beta (" + ids["beta"] + ") · idle" in line]
    tail = head[0].split(") · idle", 1)[1] if head else ""
    tail = tail[:tail.find("│")] if "│" in tail else tail
    check("the card: nothing of the transcript behind its lines", head != [] and "filler" not in tail and "handed" not in tail, tail)
    term.send(b"\x1b[<35;1;1M", 0.5)
    click(find("::beta"))
    check("a click on ::beta (an answer): beta shown", "::beta shown" in term.text(), term.text()[-1500:])
    for _ in range(4):  # back to alpha
        if find("::Gamma")[0] >= 0:
            break
        term.send(b"\x1bn", 1)  # Alt+N: the next session
    click(find("::Gamma"))
    check("a closed ::name: a first click tells it", "is closed" in term.text() and "again to restore" in term.text(), term.text()[-1500:])
    click(find("::Gamma"))
    check("a second click: restored", "::gamma restored" in term.text().lower(), term.text()[-1500:])
    listed = ask({"cmd": "list"}).get("data") or []
    check("restored: open again in the core", any(s.get("id") == ids["gamma"] and s.get("state") != "archived" for s in listed), json.dumps(listed)[:400])
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
