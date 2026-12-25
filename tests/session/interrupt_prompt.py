#!/usr/bin/env python3
# Ctrl+C in the terminal with a prompt written clears it and lets the running turn go on (it is told how to stop it); Ctrl+C on an
# empty prompt stops the running turn; nothing running, a second Ctrl+C quits.
# Usage: tests/session/interrupt_prompt.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""Ctrl+C clears the prompt first, then stops the turn."""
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

T = tempfile.mkdtemp(prefix="xc-ctrlc-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", FAKE_CLAUDE_LOG=f"{T}/fake.log", FAKE_CLAUDE_DELAY="30", TERM="xterm-256color")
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

    def send(self, data: bytes, wait: float = 0.5) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def shows(self, what: str, sec: float = 10) -> bool:
        # drawn within sec (a loaded computer draws late): never a fixed wait for what must appear
        end = time.time() + sec
        while what not in self.text() and time.time() < end:
            self.pump(0.2)
        return what in self.text()

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def interrupted() -> bool:
    # the agent got the interrupt of the turn (a control request)
    return os.path.exists(f"{T}/fake.log") and '"interrupt"' in open(f"{T}/fake.log", encoding="utf-8").read()

for folder in ("cfg", "data", "run", "cache", "work"):
    os.makedirs(f"{T}/{folder}")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n'
                 f'[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n')
term = None
try:
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():  # the popup of the start (restore / map this computer): no
        term.send(b"n", 1.5)
    ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "ctrlc"})
    term.pump(2)
    for _ in range(3):
        if "ctrlc" in term.text():
            break
        term.send(b"\x1bn", 1)  # Alt+N: the next session
    term.send(b"mute a long turn\r", 3)  # a turn that runs until it is interrupted
    check("the turn runs", "to interrupt" in term.text(), term.text()[-1200:])
    term.send(b"DRAFT-WORDS", 0.8)
    check("a prompt written while it runs", term.shows("DRAFT-WORDS"), term.text()[-1200:])
    term.send(b"\x03", 1.2)  # Ctrl+C: the prompt cleared, the turn goes on
    shown = term.text()
    check("Ctrl+C: the prompt cleared", "DRAFT-WORDS" not in shown, shown[-1200:])
    check("      the turn goes on", not interrupted() and "to interrupt" in shown, shown[-1200:])
    check("      told how to stop it", "prompt cleared" in shown, shown[-1200:])
    term.send(b"\x03", 2)  # Ctrl+C on the empty prompt: the turn stopped
    check("Ctrl+C on an empty prompt: the turn stopped", interrupted(), open(f"{T}/fake.log", encoding="utf-8").read()[-600:])
    term.pump(2)
    check("      the session not working any more", "to interrupt" not in term.text(), term.text()[-1200:])
    term.send(b"\x03", 0.6)  # nothing running, an empty prompt: asks a second one to quit
    check("Ctrl+C, nothing running: a second one quits", term.shows("again to quit"), term.text()[-1200:])
finally:
    if term:
        term.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
