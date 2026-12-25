#!/usr/bin/env python3
# A popup opened from the settings in the terminal (Settings > Code mode > Stats · xcluster's code mode: the popup of the code mode) is
# drawn over them, and Esc goes back to them on the same page and the same line, not to the sessions; the search of the settings leaves
# out the Overview and the Debug pages (their lines are the settings of the other pages again, or no setting).
# Usage: tests/ui/settings_popup_back.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""A popup opened from the settings goes back to them, where they were."""
import fcntl
import os
import pty
import re
import select
import signal
import struct
import sys
import tempfile
import termios
import time
import typing

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-setpopup-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", TERM="xterm-256color")
ROW = "Stats · xcluster's code mode"
LINE = ROW + " ."  # the line of the setting (its dots): the same words in a text of the settings (what changed in this version) are not it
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

    def until(self, ready: "typing.Callable[[], bool]", sec: float) -> bool:
        """Read the screen until ready() holds (a slow machine: the CI), sec at most."""
        end = time.time() + sec
        while not ready() and time.time() < end:
            self.pump(0.2)
        return ready()

    def send(self, data: bytes, wait: float = 0.4) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def chosen(self) -> str:
        # the label of the line chosen in the settings: the one whose value is drawn on the accent (its background not the default)
        for y, line in enumerate(self.screen.display):
            at = line.find(" [")
            if at > 0 and "·" in line[:at] and self.screen.buffer[y][at + 2].bg != "default":
                return line[:at].strip(" .*")
        return ""

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

for folder in ("cfg", "data", "run", "cache", "home"):
    os.makedirs(f"{T}/{folder}")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n')
term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():  # the popup of the start (restore / map this computer): no
        term.send(b"n", 1.5)
    term.send(b"\x1b[20~", 1.5)  # F9: the settings
    for _ in range(40):  # Tab: the next page, up to Code mode
        if LINE in term.text():
            break
        term.send(b"\t", 0.3)
    rows = [line for line in term.screen.display if re.match(r"\s*\*?\s*\S.*? \.{3,}", line)]  # the lines of the page, the cursor on the first one
    for _ in range(next((i for i, line in enumerate(rows) if "Stats · xcluster" in line), 1)):  # down to the code mode of xcluster
        term.send(b"\x1b[B", 0.6)
    check("Settings > Code mode: its line chosen", term.chosen().startswith("Stats · xcluster"), term.chosen() + " | " + term.text()[-600:])
    term.send(b"\r", 2.5)  # Enter: the popup of the code mode
    shown = term.text()
    check("Enter: the popup over the settings (still under it)", "Code mode" in shown and "Item Specific Help" in shown and "Route · of the servers" in shown
          and "heavy" in shown, shown[-1200:])
    term.send(b"\x1b", 1.0)
    shown = term.text()
    check("Esc: back to the settings, not the sessions", LINE in shown and "Item Specific Help" in shown, shown[-900:])
    check("      on the same line", term.chosen().startswith("Stats · xcluster"), term.chosen())
    term.send(b"/", 0.6)  # the search of the settings
    term.send(b"showcase", 1.0)
    shown = term.text()
    check("search: the Debug page left out", "Show everything" not in shown and "Display blocks" not in shown, shown[-900:])
    term.send(b"\x7f" * 8, 0.4)
    term.send(b"restart the sessions", 1.0)
    shown = term.text()
    check("      the Overview page left out", "Restart the sessions behind" not in shown, shown[-900:])
    term.send(b"\x7f" * 20, 0.4)
    term.send(b"typing speed", 1.0)
    check("      the other pages still found", term.until(lambda: "Typing speed" in term.text(), 15), term.text()[-900:])
finally:
    if term:
        term.kill()
    stop_instance(T)  # its core, started by the terminal
sys.exit(1 if failed else 0)
