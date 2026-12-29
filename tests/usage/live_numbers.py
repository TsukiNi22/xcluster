#!/usr/bin/env python3
# Every number of a session moves while its turn runs, at each request: totals, turns, session cost (its sub-agents in it), the row of
# the terminal, the panels, /cost, the account window as the account told it; at the end the exact values, never a step back;
# two sessions at once, restored sessions, a turn that tells no usage before its end (no fake 0).
# Usage: tests/usage/live_numbers.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The numbers of a turn under way."""
import fcntl
import json
import os
import pty
import re
import select
import signal
import struct
import termios
import time

import pyte

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import BIN, Core, check

c = Core("live-numbers", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_models.py", {"FAKE_5H": "0.1"})
pid = None
try:
    c.start("--no-global")
    sid = c.spawn("work", "hello", backend="claude/opus")
    other = c.spawn("other", "hello", backend="claude/opus")

    def status(session: str = "") -> dict:
        return c.ask({"cmd": "status", "session": session or sid}).get("data") or {}

    def tokens(session: str = "") -> int:
        return (status(session).get("tokens") or {}).get("total", -1)

    def cost(session: str = "") -> float:
        told = status(session).get("cost_usd")
        return told if isinstance(told, (int, float)) else -1.0

    def slash(text: str, session: str = "") -> str:
        return json.dumps(c.ask({"cmd": "slash", "session": session or sid, "text": text}), ensure_ascii=False)

    def window() -> dict:
        data = c.ask({"cmd": "usage", "vendor": "anthropic"}).get("data") or [{}]
        return data[0].get("five_hour") or {}

    c.wait(lambda: status().get("state") == "idle" and status(other).get("state") == "idle", 30)
    check("a finished turn: exact", tokens() == 1000000 and abs(cost() - 0.5) < 1e-6 and "~" not in status()["tokens"]["label"], f"{tokens()} {cost()}")
    c.wait(lambda: window().get("used_percent") == 10, 20)
    time.sleep(3) # the scale of the window measured (the next tick)

    c.ask({"cmd": "send", "session": sid, "text": "hold sub"})
    c.ask({"cmd": "send", "session": other, "text": "hold"})
    c.wait(lambda: tokens() == 2000000 and tokens(other) == 2000000, 30)
    first = cost()
    check("mid-turn: the total has the running turn", tokens() == 2000000, str(tokens()))
    check("     the session cost too, its sub-agent priced in it", first > cost(other) > 0.5, f"{first} {cost(other)}")
    check("     two sessions at once", tokens(other) == 2000000, str(tokens(other)))
    told = slash("/cost")
    check("     /cost: ~ and the turn counted", "cost ~$" in told and "in 2 turn(s)" in told, told[:400])
    check("     the window: the account's number, no guess of its own", window().get("used_percent") == 10 and "estimated_percent" not in window(), json.dumps(window()))

    pid, fd = pty.fork()
    if pid == 0:
        os.execve(BIN, [BIN, "--tty"], c.env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 60, 170, 0, 0))
    screen = pyte.Screen(170, 60)
    feed = pyte.ByteStream(screen)

    def pump(sec: float) -> str:
        end = time.time() + sec
        while time.time() < end:
            if select.select([fd], [], [], 0.05)[0]:
                try:
                    feed.feed(os.read(fd, 1 << 16))
                except OSError:
                    break
        return "\n".join(line.rstrip() for line in screen.display)

    if "asked again at the next start" in pump(5):
        os.write(fd, b"n")
    drawn = pump(4)
    check("     the terminal shows them mid-turn", "2.0M" in drawn or "2M" in drawn, drawn[-3000:])

    open(f"{c.T}/go-1", "w", encoding="utf-8").close()
    c.wait(lambda: tokens() == 3000000, 30)
    check("the next request: it rises again", tokens() == 3000000 and cost() > first, f"{tokens()} {first} -> {cost()}")
    later = pump(4)
    check("     in the terminal too, with no key pressed", "3.0M" in later or "3M" in later, later[-3000:])

    open(f"{c.T}/go-2", "w", encoding="utf-8").close()
    c.wait(lambda: status().get("state") == "idle" and status(other).get("state") == "idle", 30)
    check("at the end: the exact values", tokens() == 3000000 and abs(cost() - 1.0) < 1e-6 and re.search(r"~\d[\d.]*[kM]?(?![\d.kM%])", status()["tokens"]["label"]) is None,  # its % of the window: an estimate, ~
          f"{tokens()} {cost()} {status()['tokens']['label']}")
    told = slash("/cost")
    check("     /cost: exact, no ~", "cost $1.0" in told and "in 2 turn(s)" in told, told[:400])

    os.remove(f"{c.T}/go-1")
    os.remove(f"{c.T}/go-2")
    c.ask({"cmd": "send", "session": sid, "text": "hold quiet"})
    c.wait(lambda: status().get("state") == "working", 20)
    quiet = pump(4)
    check("no usage told before the end: said so, never a 0", "not known yet" in quiet, quiet[-3000:])
    check("     the finished ones stay", tokens() == 3000000 and abs(cost() - 1.0) < 1e-6, f"{tokens()} {cost()}")
    open(f"{c.T}/go-1", "w", encoding="utf-8").close()
    open(f"{c.T}/go-2", "w", encoding="utf-8").close()
    c.wait(lambda: status().get("state") == "idle", 30)
    before = (tokens(), cost())
    check("the core alive", c.core is not None and c.core.poll() is None)
    os.kill(pid, signal.SIGKILL)
    pid = None
    c.stop()
    c.start("--no-global")
    check("restored: the same totals", c.wait(lambda: (tokens(), cost()) == before, 20), f"{before} -> {(tokens(), cost())}")
finally:
    if pid:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass
    c.clean()
fake_harness.finish()
