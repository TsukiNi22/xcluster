#!/usr/bin/env python3
# The live block of a session (the line of the turn going on, its tools, the prompts queued or given) is pinned at the bottom of the transcript,
# just above the prompt, also when the transcript is shorter than its view: never floating under the last entry with an empty space under it;
# the entries stay at the top.
# Usage: tests/ui/live_bottom.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The live block of a short transcript, at the bottom of its view."""
import fcntl
import json
import os
import pty
import select
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import termios
import time
from typing import Callable

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-livebottom-")
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", FAKE_CLAUDE_DELAY="40", XCLUSTER_TEST="1", TERM="xterm-256color",
           XCLUSTER_DISCOVERY_PORT=str(35500 + (os.getpid() + 59) % 1500))
failed = False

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

def until(test: Callable[[], bool], seconds: float = 8) -> bool:
    end = time.time() + seconds
    while time.time() < end:
        if test():
            return True
        time.sleep(0.1)
    return test()

def state(sid: str) -> str:
    return ask({"cmd": "status", "session": sid}).get("data", {}).get("state", "")

class Term:
    """xcluster --tty in a pseudo terminal, its screen read by pyte."""

    def __init__(self):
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

    def send(self, data: bytes, wait: float = 0.8) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def alive(self) -> bool:
        return os.waitpid(self.pid, os.WNOHANG) == (0, 0)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

LEFT = 110  # the columns of the transcript (the panels of the session on the right)

def rows() -> list:
    return [line[:LEFT].rstrip() for line in term.screen.display]

def row_of(test: Callable[[str], bool]) -> int:
    return next((i for i, line in enumerate(rows()) if test(line)), -1)

def blank_under(row: int) -> int:
    """The blank rows of the transcript right under a row."""
    count = 0
    for line in rows()[row + 1:]:
        if line.strip():
            break
        count += 1
    return count

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
until(lambda: os.path.exists(f"{T}/sock"), 10)
time.sleep(1)
term = None
try:
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "w"})["data"]["id"]
    until(lambda: state(sid) == "idle", 10)
    ask({"cmd": "send", "session": sid, "text": "first words"})  # a transcript of a few lines
    until(lambda: state(sid) == "idle", 10)
    term = Term()
    term.pump(3)
    if "asked again at the next start" in term.text():  # the map of this computer: not now
        term.send(b"n", 1)
    ask({"cmd": "send", "session": sid, "text": "mute"})  # a turn without a word until interrupted
    turn = lambda line: "to interrupt" in line and "(turn " in line
    until(lambda: state(sid) == "working", 5)
    until(lambda: (term.pump(0.3) or True) and row_of(turn) >= 0, 5)
    at = row_of(turn)
    check("a short transcript: the line of the turn at its bottom, just above the prompt", at > 25 and blank_under(at) <= 2,
          f"row {at}, {blank_under(at)} blank rows under it\n" + term.text())
    check("     its entries still at the top", 0 <= row_of(lambda line: "first words" in line) < 12, term.text())
    ask({"cmd": "send", "session": sid, "text": "a prompt sent meanwhile"})
    waiting = lambda line: ("queued: " in line or "given: " in line) and "a prompt sent meanwhile" in line
    until(lambda: (term.pump(0.3) or True) and row_of(waiting) >= 0, 5)
    at, line = row_of(waiting), row_of(turn)
    check("a prompt queued meanwhile: under the line of the turn, both at the bottom", at > line > 25 and blank_under(at) <= 2,
          f"turn row {line}, queued row {at}, {blank_under(at)} blank rows under it\n" + term.text())
    ask({"cmd": "interrupt", "session": sid})
finally:
    if term is not None:
        term.kill()
    core.terminate()
    try:
        core.wait(15)
    except subprocess.TimeoutExpired:
        core.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
