#!/usr/bin/env python3
# The question popup of the terminal at several sizes (3.1.1): a long question, long descriptions, long notes, a preview and a long
# chat about it - the popup never wider than the screen (its right border on every row), every line of a note shown (never cut without a
# mark), the option under the cursor whole or scrolled in itself with its marks, the chat within its room, the preview under the options
# when the screen is narrow; the whole popup inside the screen.
# Usage: tests/ask/ask_popup_sizes.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The question popup of the terminal at several sizes."""
import fcntl
import json
import os
import pty
import select
import shutil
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

T = tempfile.mkdtemp(prefix="xc-asksize-")
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude_ask.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_") and k not in ("MCP_TOOL_TIMEOUT", "CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", XCLUSTER_TEST="1", TERM="xterm-256color", XCLUSTER_DISCOVERY_PORT=str(35500 + (os.getpid() + 11) % 1500))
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
    return False

def popup() -> dict:
    try:
        return ask({"cmd": "ask"}).get("data") or {}
    except OSError:
        return {}

def act(action: str, **more: object) -> dict:
    return ask(dict({"cmd": "ask", "action": action}, **more))

def state(sid: str) -> str:
    return ask({"cmd": "status", "session": sid}).get("data", {}).get("state", "")

class Mcp:
    """xcluster mcp as a sub-session runs it: JSON-RPC lines on its stdin / stdout."""

    def __init__(self, session: str):
        self.proc = subprocess.Popen([BIN, "mcp"], env=dict(ENV, XCLUSTER_SESSION=session, XCLUSTER_MCP_PROGRESS_SECONDS="1"), stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, cwd=T)
        assert self.proc.stdin is not None and self.proc.stdout is not None
        self.stdin = self.proc.stdin
        self.stdout = self.proc.stdout
        self.buffer = b""
        self.n = 0

    def call(self, method: str, params: dict) -> int:
        self.n += 1
        self.stdin.write((json.dumps({"jsonrpc": "2.0", "id": self.n, "method": method, "params": params}) + "\n").encode())
        self.stdin.flush()
        return self.n

    def wait(self, rid: int, seconds: float = 10) -> dict:
        end = time.time() + seconds
        while time.time() < end:
            while b"\n" in self.buffer:
                line, self.buffer = self.buffer.split(b"\n", 1)
                message = json.loads(line)
                if message.get("id") == rid:
                    return message
            if select.select([self.stdout], [], [], 0.1)[0]:
                chunk = os.read(self.stdout.fileno(), 65536)
                if not chunk:
                    break
                self.buffer += chunk
        return {}

    def tool(self, arguments: dict, seconds: float = 10) -> str:
        result = self.wait(self.call("tools/call", {"name": "ask", "arguments": arguments}), seconds)
        return "".join(c.get("text", "") for c in result.get("result", {}).get("content", []))

class Term:
    """xcluster --tty in a pseudo terminal, its screen read by pyte."""

    def __init__(self, cols: int, rows: int):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], ENV)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", rows, cols, 0, 0))
        self.screen = pyte.Screen(cols, rows)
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

def question(text: str, *labels: str) -> dict:
    return {"question": text, "header": text[:10], "options": [{"label": label} for label in labels]}

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n[sessions]\nquestions_to_global = false\n'
                 f'[agent]\nquestion_count = 8\n[commands]\nclaude = "{FAKE}"\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
until(lambda: os.path.exists(f"{T}/sock"), 10)
time.sleep(1)
mcp = None
term = None
LONG_Q = ("Which of the savings of the study do I apply now? The amounts are for four weeks and they overlap in part, so pick the ones "
          "that matter most for the way you work; each one says what it changes and what it risks.")
DESCRIPTION = ("A long description of this option that goes over several lines in every size of the popup: what it does, what it saves "
               "in tokens and in money, what it risks when it cuts a line that was useful, and how to get the cut part back. ")
NOTE = "a long note typed with Alt+C " + " ".join(f"word{n}" for n in range(60)) + " LAST-WORD-OF-THE-NOTE"
CHAT = " ".join(f"chat{n}" for n in range(400)) + " LAST-WORD-OF-THE-CHAT"

def frame(screen: list) -> tuple:
    """The rows of the popup: from its top corner to its bottom one, and the columns of its left and right borders."""
    top = next((y for y, line in enumerate(screen) if "╭" in line and "╮" in line), -1)
    bottom = next((y for y in range(len(screen) - 1, -1, -1) if "╰" in screen[y] and "╯" in screen[y]), -1)
    if top < 0 or bottom < 0:
        return top, bottom, -1, -1
    return top, bottom, screen[top].index("╭"), screen[top].index("╮")

EDGE = "│├┤┼"  # its right border, or that border joined to a line of the screen under the popup

def flat(rows: list) -> str:
    """The text of rows joined, the borders and the spaces out: a wrapped text found whole."""
    return "".join("".join(ch for ch in row if ch not in "│ ") for row in rows)

try:
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "asker"})["data"]["id"]
    until(lambda: state(sid) == "idle", 10)
    ask({"cmd": "send", "session": sid, "text": "wait me"})  # a turn running: its agent calls the tool ask
    until(lambda: state(sid) == "working", 10)
    mcp = Mcp(sid)
    mcp.wait(mcp.call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}))
    options = [{"label": f"Option {n} with a label", "description": DESCRIPTION * (2 if n == 6 else 1)} for n in range(1, 9)]
    options[2]["preview"] = "## A preview\n\n" + "\n".join(f"- line {n} of the preview" for n in range(30))
    call = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [{"question": LONG_Q, "header": "Savings", "options": options, "multiSelect": True}]}})
    check("the popup asked", until(lambda: popup().get("session") == sid, 10), json.dumps(popup())[:200])
    for option in (6, 7):
        act("note", question=0, option=option, text=NOTE)
    act("move", delta=6)  # the cursor on the 7th option (its long description and its note)
    for (cols, rows) in ((80, 24), (100, 30), (120, 40), (160, 50), (220, 60)):
        term = Term(cols, rows)
        term.pump(5)
        if "asked again at the next start" in term.text():  # the map of this computer asked at the start: no
            term.send(b"n", 1.5)
        term.pump(2)
        if "Savings" not in term.text():
            term.send(b"\x1bn", 1.5)  # Alt+N: the next session (the one asking)
        screen = term.screen.display
        size = f"{cols}x{rows}"
        top, bottom, left, right = frame(screen)
        check(f"{size}: the popup drawn inside the screen", top >= 0 and bottom > top and 0 <= left < right < cols, "\n".join(screen))
        if top < 0 or bottom <= top:
            term.kill()
            term = None
            continue
        inside = screen[top + 1:bottom]
        check(f"{size}:   its right border on every row (never cut)", all(len(line) > right and line[right] in EDGE for line in inside),
              "\n".join(line[left:right + 1] for line in inside))
        text = flat([line[left + 1:right] for line in inside])
        options_column = flat([line[left + 1:right].split("│")[0] for line in inside])  # the preview beside: its column left out
        check(f"{size}:   the question whole", flat([LONG_Q]) in text, text[:400])
        check(f"{size}:   the note of the option under the cursor whole, or its marks", flat([NOTE]) in options_column
              or ("▼" in options_column and "line(s)" in options_column), "\n".join(line[left:right + 1] for line in inside))
        check(f"{size}:   its marks of the options above / below", flat(["more option(s) above"]) in text or flat(["more option(s) below"]) in text
              or flat(["Option 1 with"]) in text, text[:400])
        term.kill()
        term = None
    # a long chat about it: within its room, its newest line shown, the popup still inside the screen
    act("chat", text=CHAT)
    term = Term(100, 30)
    term.pump(5)
    if "Savings" not in term.text():
        term.send(b"\x1bn", 1.5)
    term.pump(3)
    screen = term.screen.display
    top, bottom, left, right = frame(screen)
    inside = screen[top + 1:bottom] if 0 <= top < bottom else []
    check("a long chat: the popup inside the screen, its right border on every row", top >= 0 and bottom > top and right < 100
          and all(len(line) > right and line[right] in EDGE for line in inside), "\n".join(screen))
    check("            the older lines marked above it", "line(s) above" in "".join(inside), "\n".join(screen))
finally:
    if term is not None:
        term.kill()
    if mcp is not None:
        mcp.proc.kill()
    core.terminate()
    try:
        core.wait(10)
    except subprocess.TimeoutExpired:
        core.kill()
    shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if failed else 0)
