#!/usr/bin/env python3
# Ctrl+K: a search being typed ("compact:g", the ':' with nothing after it) while the list scrolls and is made again: the
# interface stays, its search never asks the core about a session which is not one, and never ends on a refusal of it.
# Usage: tests/ui/palette_search.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""A search of the palette being typed never ends the terminal interface."""
import fcntl
import os
import pty
import select
import signal
import struct
import sys
import tempfile
import termios
import time

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-palette-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", TERM="xterm-256color")
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

class Term:
    def __init__(self) -> None:
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], ENV)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 50, 160, 0, 0))
        self.screen = pyte.Screen(160, 50)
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

    def send(self, data: bytes, wait: float = 0.4) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def alive(pid: int) -> bool:
    return os.waitpid(pid, os.WNOHANG) == (0, 0)

for folder in ("cfg", "data", "run", "cache", "home"):
    os.makedirs(f"{T}/{folder}")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n')
term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():  # the popup of the start (map this computer): no
        term.send(b"n", 1.5)
    term.send(b"\x0b", 1.5)  # Ctrl+K: the palette
    for char in "compact:":
        term.send(char.encode(), 0.15)
        term.send(b"\x1b[<65;80;25M", 0.05)  # the wheel over it: scrolled while typing
    term.pump(9)  # the list of the palette is old: the next key has it made again, filtered again when it comes back
    term.send(b"g", 0.2)
    term.send(b"\x1b[<65;80;25M", 2.5)
    check("the interface lives after 'compact:g'", alive(term.pid), term.text()[-900:])
    check("no refusal of the core shown for a search", "matches several" not in term.text() and "no session '" not in term.text(), term.text()[-900:])
    check("the search is there, no confirmation of a compaction", "compact:g" in term.text() and "Compact now" not in term.text(), term.text()[-900:])
    term.send(b"\x1b", 0.8)
    term.send(b"still here", 1.0)
    check("Esc closes it, the prompt takes the keys", alive(term.pid) and "still here" in term.text(), term.text()[-900:])
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
