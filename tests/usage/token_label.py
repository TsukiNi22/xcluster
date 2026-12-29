#!/usr/bin/env python3
# The token label of a session row in the terminal (3.7.0): [ui] tokens_format weighted shows the weighted count (~N) in the row, both /
# raw the raw total, changed live.
# Usage: tests/usage/token_label.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The token label of a session row, by its format."""
import fcntl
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

c = Core("token-label", '[ui]\nnotify = false\nmachine_days = 0\ntokens_format = "weighted"\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_usage.py")
try:
    c.start("--no-global")
    sid = c.spawn("rowed", "hello")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20)
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(BIN, [BIN, "--tty"], c.env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 45, 160, 0, 0))
    screen = pyte.Screen(160, 45)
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

    def row() -> str:
        # its line in the list of the sessions (the name, then the label before the next column)
        for line in screen.display:
            found = re.search(r"rowed[^│┃|]*", line)
            if found and "mode " not in found.group(0) and re.search(r"\d", found.group(0)): # not the header of the session
                return found.group(0)
        return ""

    try:
        if "asked again at the next start" in pump(5):
            os.write(fd, b"n")
        pump(2)
        weighted = row()
        check("tokens_format weighted: the row shows ~ the weighted count", re.search(r"~\d[\d.]*[kM]?", weighted) is not None, weighted or pump(0)[-2000:])
        c.ask({"cmd": "settings_set", "section": "ui", "key": "tokens_format", "value": "raw"})
        pump(4)
        raw = row()
        check("     raw, changed live: the raw total, no ~", re.search(r"\d[\d.]*[kM]?", raw) is not None and re.search(r"~\d[\d.]*[kM]?(?![\d.kM%])", raw) is None,  # its % of the window: an estimate, ~
              raw or pump(0)[-2000:])
        check("     the interface still running (a dead one leaves its last screen)", os.waitpid(pid, os.WNOHANG) == (0, 0))
    finally:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
