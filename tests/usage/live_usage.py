#!/usr/bin/env python3
# The context and the tokens of a turn grow while it streams: the prompt and the output guessed (~4 characters a token, marked estimated),
# replaced by the real ones as soon as the API tells them (message_start, message_delta), the mark gone; the Cost panel: the turn's cost by part, live.
# Usage: tests/usage/live_usage.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The context and the tokens guessed while a turn streams."""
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
import fake_harness
from fake_harness import BIN, Core, check

c = Core("live-usage", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_stream.py",
         {"FAKE_CHUNKS": "8", "FAKE_EVERY": "0.2", "FAKE_PAUSE": "4"})
try:
    c.start("--no-global")
    sid = c.spawn("stream", "p" * 4000)
    status = lambda: c.ask({"cmd": "status", "session": sid}).get("data") or {}
    context = lambda: status().get("context") or {}
    c.wait(lambda: "PROMPT" in c.log(), 15, 0.1)
    c.wait(lambda: context().get("estimated", False), 3, 0.1)
    check("the prompt sent, not read yet: guessed in the context", context().get("estimated") is True and context().get("used", 0) >= 1000, str(context()))
    check("half streamed: the context guessed past what the API told", c.wait(lambda: "HALF" in c.log(), 15, 0.1) and c.wait(
        lambda: context().get("estimated") is True and context().get("used", 0) >= 5000 + 350, 3, 0.1), str(context()))
    current = status().get("tokens", {}).get("detail", {}).get("current", {})
    check("     the output of the turn guessed too", current.get("output", 0) >= 350, str(current))
    check("told: the real ones, the mark gone", c.wait(lambda: "DONE" in c.log(), 15, 0.1) and c.wait(
        lambda: not context().get("estimated", False) and context().get("used") == 5777, 3, 0.1), str(context()))
    check("     the output of the turn: its real one", status().get("tokens", {}).get("detail", {}).get("current", {}).get("output") == 777, str(status().get("tokens")))
    c.wait(lambda: c.listed(sid).get("state") == "idle", 15)
    check("the turn over: nothing guessed", not context().get("estimated", False) and context().get("used") == 5777, str(context()))

    # the panels of the terminal: ~ on what is guessed, the cost of the turn running
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(BIN, [BIN, "--tty"], c.env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 50, 160, 0, 0))
    screen = pyte.Screen(160, 50)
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
    try:
        text = pump(5)
        if "asked again at the next start" in text:
            os.write(fd, b"n")
        pump(1.5)
        c.ask({"cmd": "send", "session": sid, "text": "again"})
        c.wait(lambda: c.log().count("HALF") == 2, 15, 0.1)
        text = pump(1.5)
        check("the terminal: the context guessed marked ~", "~5" in text and "/ 200k" in text, text[-2500:])
        check("     the tokens of the turn too, its cost guessed", "this turn" in text, text[-2500:])
        check("     its cost by part, live (input, output)", "· input" in text and "· output" in text, text[-2500:])
        live = (c.ask({"cmd": "status", "session": sid}).get("data") or {}).get("turn_cost") or {}
        check("     the web page too: the turn's cost and its parts in the state", isinstance(live.get("usd"), (int, float))
              and {"input", "output"} <= {p.get("name") for p in live.get("parts", [])}, json.dumps(live))
        c.wait(lambda: c.log().count("DONE") == 2, 15, 0.1)
        text = pump(1.5)
        check("     told: the mark gone", "5.8k / 200k" in text and "~5" not in text, text[-2500:])
    finally:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass
    check("the core alive", c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
