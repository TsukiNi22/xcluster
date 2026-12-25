#!/usr/bin/env python3
# The information popups of the terminal (/info, /mcp, /usage, /jobs...): their titles, their tables in a frame with round corners (a column
# of numbers to the right), their notes; a message taller than the screen scrolls (↑↓, PgUp / PgDn), the hint tells where it is.
# Usage: tests/ui/info_popups.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The information popups of the terminal: styled, boxed, scrolled."""
import fcntl
import json
import os
import pty
import re
import select
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import termios
import time

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

ROOT = tempfile.mkdtemp(prefix="xc-infopopups-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
failed = False
used = 0

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

class Term:
    def __init__(self, env: dict) -> None:
        self.ended = False
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], env)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 50, 160, 0, 0))
        self.screen = pyte.Screen(160, 50)
        self.stream = pyte.ByteStream(self.screen)

    def pump(self, sec: float) -> None:
        end = time.time() + sec
        while time.time() < end:
            if select.select([self.fd], [], [], 0.05)[0]:
                try:
                    chunk = os.read(self.fd, 1 << 16)
                except OSError:
                    return
                try:
                    self.stream.feed(chunk)
                except TypeError:
                    pass

    def first_frame(self) -> None:
        # the interface drawn (a build with sanitizers on a busy machine: seconds), the map of this computer asked at its start answered
        end = time.time() + 40
        while time.time() < end and "xcluster" not in self.text():
            self.pump(0.2)
        self.pump(1.5)
        if "asked again at the next start" in self.text():
            self.send(b"n", 1.5)

    def text(self) -> str:
        return "\n".join(line.rstrip() for line in self.screen.display)

    def send(self, data: bytes, wait: float = 0.6) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def paste(self, text: str, wait: float = 1.0) -> None:
        self.send(b"\x1b[200~" + text.encode() + b"\x1b[201~", wait)

    def alive(self) -> bool:
        if self.ended:
            return False
        self.ended = os.waitpid(self.pid, os.WNOHANG)[0] != 0
        return not self.ended

    def wait_for(self, word: str, sec: float) -> float:
        began = time.time()
        while time.time() - began < sec:
            self.pump(0.1)
            if word in self.text():
                return time.time() - began
        return -1.0

    def kill(self) -> None:
        if self.alive():
            os.kill(self.pid, signal.SIGKILL)
            os.waitpid(self.pid, 0)
            self.ended = True

class Box:
    def __init__(self, extra: str = "") -> None:
        global used
        used += 1
        self.T = f"{ROOT}/{used}"
        T = self.T
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
        self.env.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
                        HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", TERM="xterm-256color", XCLUSTER_NO_SUPERVISOR="1")
        for folder in ("cfg", "data", "run", "cache", "home", "work"):
            os.makedirs(f"{T}/{folder}", mode=0o700)
        open(f"{T}/fake.log", "w", encoding="utf-8").close()
        with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
            config.write('[global]\nenabled = false\n[ui]\nnotify = false\nstart_menu = false\nmachine_days = 0\n[user]\nnickname = "t"\nemail = "t@t.t"\nnotes = "t"\neditor = "vi"\nlanguage = "en"\n'
                         f'[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n' + extra)
        self.core = subprocess.Popen([BIN, "serve", "--no-global"], env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            if os.path.exists(f"{T}/sock"):
                break
            time.sleep(0.1)
        time.sleep(0.5)
        self.term = None

    def ask(self, request: dict) -> dict:
        s = socket.socket(socket.AF_UNIX)
        s.settimeout(60)
        s.connect(f"{self.T}/sock")
        s.sendall((json.dumps(request) + "\n").encode())
        data = b""
        while not data.endswith(b"\n"):
            chunk = s.recv(1 << 20)
            if not chunk:
                break
            data += chunk
        s.close()
        return json.loads(data or b"{}")

    def terminal(self, wait: float = 4) -> Term:
        self.term = Term(self.env)
        self.term.pump(wait)
        self.term.first_frame()
        return self.term

    def close(self) -> None:
        if self.term is not None:
            self.term.kill()
        if self.core.poll() is None:
            self.core.terminate()
            try:
                self.core.wait(15)
            except subprocess.TimeoutExpired:
                self.core.kill()
        stop_instance(self.T)

boxes = []
try:
    box = Box()
    boxes.append(box)
    sid = box.ask({"cmd": "spawn", "cwd": f"{box.T}/work", "name": "shown"})["data"]["id"]
    term = box.terminal(4)
    for _ in range(4):
        if "shown" in term.text().split("\n")[0] or "› " in term.text():
            break
        term.send(b"\x1bn", 1.0)
    term.send(b"/info\r", 2.0)
    shown = term.text()
    if os.environ.get("SHOW"):
        print(shown)
    check("/info: its title", "▍shown (" in shown, shown[-1500:])
    check("     a table of name | value in a frame with round corners", "╭" in shown and "╰" in shown and "│ category" in shown and "│ folder" in shown, shown[-1500:])
    term.send(b"\x1b", 0.8)
    term.send(b"/mcp\r", 1.5)
    shown = term.text()
    if os.environ.get("SHOW"):
        print(shown)
    check("/mcp: a header row and its rule", "│ server" in shown and "├" in shown and "┼" in shown, shown[-1500:])
    term.send(b"\x1b", 0.8)
    term.send(b"/jobs\r", 1.5)
    shown = term.text()
    if os.environ.get("SHOW"):
        print(shown)
    check("/jobs: its title, nothing running", "▍Background jobs" in shown and "working session runs" in shown, shown[-1500:])
    term.send(b"\x1b", 0.8)
    term.send(b"/usage\r", 2.0)
    shown = term.text()
    if os.environ.get("SHOW"):
        print(shown)
    lines = shown.split("\n")
    head = next((line for line in lines if "│ scope" in line), "")
    row = next((line for line in lines if "│ this session" in line), "")
    check("/usage: its scopes in a table with its header", "▍Usage (anthropic)" in shown and head != "" and row != "", shown[-2000:])
    check("     the columns lined up (the header over its cells)", head.index("│ tokens") < row.index(" 0 │") and len(head.rstrip()) == len(row.rstrip()) or head.count("│") == row.count("│"), head + "\n" + row)
    term.send(b"\x1b", 0.8)
    term.send(b"/tokens\r", 2.5)
    shown = term.text()
    if os.environ.get("SHOW"):
        print(shown)
    check("/tokens: framed", "╭" in shown and "Escape / Enter: close" in shown, shown[-2000:])
    term.send(b"\x1b", 0.8)
    # a message taller than the screen (/skills with many of them): scrolled, the hint tells where
    for k in range(400):
        os.makedirs(f"{box.T}/home/.claude/skills/a-rather-long-skill-name-{k:03d}", exist_ok=True)
        open(f"{box.T}/home/.claude/skills/a-rather-long-skill-name-{k:03d}/SKILL.md", "w", encoding="utf-8").close()
    term.send(b"/skills\r", 2.5)
    shown = term.text()
    if os.environ.get("SHOW"):
        print(shown)
    check("a long message: its hint tells the rows shown", "PgUp PgDn: scroll (1-" in shown, shown[-1500:])
    term.send(b"\x1b[6~", 1.0)
    later = term.text()
    where = re.search(r"scroll \((\d+)-(\d+) / (\d+)\)", later)
    check("     PgDn: further down", where is not None and int(where.group(1)) > 1 and "skill-name-000" not in later, later[-1500:])
    term.send(b"\x1b[5~", 1.0)
    check("     PgUp: back to the top", "PgUp PgDn: scroll (1-" in term.text(), term.text()[-1500:])
    term.send(b"\x1b", 0.8)
    check("     Esc: closed", "PgUp PgDn" not in term.text(), term.text()[-800:])
    box.close()
finally:
    for box in boxes:
        box.close()
    stop_instance(ROOT)
sys.exit(1 if failed else 0)
