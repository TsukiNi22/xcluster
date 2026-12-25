#!/usr/bin/env python3
# /usage in the terminal: the table by instance ends with a total under a rule; with more instances than the popup holds, only its rows
# scroll (↑↓, PgUp / PgDn, Home / End, the wheel) between its header and its total, both always in sight, the rows out of sight told (▲ n, ▼ n).
# Usage: tests/usage/usage_total.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The total of /usage, always in sight."""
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
import typing

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-usagetotal-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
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

    def until(self, ready: "typing.Callable[[], bool]", sec: float) -> bool:
        """Read the screen until ready() holds (a slow machine: the CI, a build with sanitizers), sec at most."""
        end = time.time() + sec
        while not ready() and time.time() < end:
            self.pump(0.2)
        return ready()

    def settled(self, quiet: float = 1.5, sec: float = 60) -> None:
        """Read until the screen shows something and stopped changing for quiet seconds (sec at most)."""
        end = time.time() + sec
        shown, since = self.text(), time.time()
        while time.time() < end and (not shown.strip() or time.time() - since < quiet):
            self.pump(0.2)
            if self.text() != shown:
                shown, since = self.text(), time.time()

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
NAMES = [f"inst{n:02d}" for n in range(1, 26)]
for n, name in enumerate(NAMES):  # 25 independent instances (stopped), each its ledger: more rows than the popup holds
    os.makedirs(f"{T}/data/instances/{name}")
    with open(f"{T}/data/instances/{name}/usage.jsonl", "w", encoding="utf-8") as out:
        out.write(json.dumps({"time": int(time.time()) - 60, "vendor": "anthropic", "model": "claude-sonnet-5-5", "session": f"s-{name}",
                              "tokens": 1000 * (n + 1), "cache": 0, "cost": 0.01, "cost_known": True, "input": 1000 * (n + 1), "output": 0}) + "\n")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n'
                 f'[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n')

def shown_names() -> list:
    return [name for name in NAMES if f" {name} " in term.text()]

term = None
try:
    term = Term()
    term.settled()
    if "asked again at the next start" in term.text():  # the popup of the start (restore / map this computer): no
        term.send(b"n", 1.5)
    ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "usage"})
    term.settled()
    for _ in range(3):
        if "usage" in term.text():
            break
        term.send(b"\x1bn")  # Alt+N: the next session
        term.settled()
    term.send(b"/usage", 0.5)
    term.send(b"\r")
    term.until(lambda: "By instance" in term.text() and "total (26)" in term.text(), 60)  # 25 ledgers read
    term.settled()
    shown = term.text()
    check("/usage: the table by instance with its total", "By instance" in shown and "total (26)" in shown, shown[-2500:])
    names = shown_names()
    check("      too many rows: a part of them shown, the rest told", 0 < len(names) < 25 and "▼ " in shown, str(names) + " | " + shown[-2500:])
    check("      the whole popup fits (only the rows scroll)", "PgUp PgDn: the rows (1-" in shown and "PgUp PgDn: scroll" not in shown, shown[-400:])
    first = names[0] if names else ""
    term.send(b"\x1b[B" * 5)  # Down: the rows scroll, the header and the total stay
    term.until(lambda: "▲ 5" in term.text(), 30)
    shown = term.text()
    check("Down: the rows scrolled", first not in shown_names() and "▲ 5" in shown, str(shown_names()) + " | " + shown[-2500:])
    check("      the header and the total still there", "lifetime" in shown and "total (26)" in shown, shown[-2500:])
    term.send(b"\x1b[F")  # End: the last rows
    term.until(lambda: "inst25" in term.text() and "▼ " not in term.text(), 30)
    check("End: the last instance shown, nothing more below", "inst25" in term.text() and "▼ " not in term.text(), term.text()[-2500:])
    term.send(b"\x1b[H")  # Home: back to the first
    term.until(lambda: "▲ " not in term.text(), 30)
    check("Home: the first rows again", first in shown_names() and "▲ " not in term.text(), str(shown_names()))
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
