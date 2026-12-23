#!/usr/bin/env python3
# The fields of the question popup of the terminal and the clipboard (3.21.1): the hint of an empty field never cut by the keys beside
# it, Ctrl+V of a picture in the line told to the session (Alt+R) attached to the session asking and sent with the message, the chat
# about the question (Alt+C) taking text only, an empty clipboard told. A fake wl-paste: the clipboard of this computer never read.
# Usage: tests/ask/ask_field_paste.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""Ctrl+V in the fields of the question popup."""
import fcntl
import json
import os
import pty
import re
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

T = tempfile.mkdtemp(prefix="xc-askpaste-")
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude_ask.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_") and k not in ("MCP_TOOL_TIMEOUT", "CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", XCLUSTER_TEST="1", TERM="xterm-256color", XCLUSTER_DISCOVERY_PORT=str(35500 + (os.getpid() + 17) % 1500),
           PATH=f"{T}/bin:" + os.environ.get("PATH", ""), WAYLAND_DISPLAY="wayland-test")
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

    def text(self, rid: int, seconds: float = 10) -> str:
        result = self.wait(rid, seconds)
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

    def wait_for(self, mark: str, sec: float) -> bool:
        end = time.time() + sec
        while time.time() < end:
            self.pump(0.2)
            if mark in self.text():
                return True
        return False

    def open_popup(self) -> None:
        self.pump(5)
        if "asked again at the next start" in self.text():  # the map of this computer asked at the start: no
            self.send(b"n", 1.5)
        self.pump(1.5)
        if "Savings" not in self.text():
            self.send(b"\x1bn", 1.5)  # Alt+N: the next session (the one asking)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def clipboard(types: str, image: bytes = b"") -> None:
    with open(f"{T}/clip/types", "w", encoding="utf-8") as out:
        out.write(types)
    with open(f"{T}/clip/image", "wb") as out:
        out.write(image)

for folder in ("cfg", "data", "run", "cache", "home", "work", "bin", "clip"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/bin/wl-paste", "w", encoding="utf-8") as out:
    out.write(f"""#!/usr/bin/env python3
import os, sys
clip = "{T}/clip"
types = open(clip + "/types").read()
if not types:
    sys.stderr.write("Nothing is copied\\n")
    sys.exit(1)
if "--list-types" in sys.argv:
    print(types)
    sys.exit(0)
os.write(1, open(clip + "/image", "rb").read())
""")
os.chmod(f"{T}/bin/wl-paste", 0o755)
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n[sessions]\nquestions_to_global = false\n'
                 f'[agent]\nquestion_count = 8\n[commands]\nclaude = "{FAKE}"\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
until(lambda: os.path.exists(f"{T}/sock"), 10)
time.sleep(1)
mcp = None
term = None
PICTURE = bytes.fromhex("89504e470d0a1a0a") + b"\0" * 64
CUT = re.compile(r"Alt\+En(?!ter new line)")

try:
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "asker"})["data"]["id"]
    until(lambda: state(sid) == "idle", 10)
    ask({"cmd": "send", "session": sid, "text": "wait me"})  # a turn running: its agent calls the tool ask
    until(lambda: state(sid) == "working", 10)
    mcp = Mcp(sid)
    mcp.wait(mcp.call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}))
    call = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [{"question": "Which of the savings do I apply?", "header": "Savings",
                    "options": [{"label": "All"}, {"label": "None"}]}]}})
    check("the popup asked", until(lambda: popup().get("session") == sid, 10), json.dumps(popup())[:200])

    # the hint of the empty line: whole segments only, at every width
    for (cols, rows) in ((80, 24), (100, 30), (160, 45)):
        term = Term(cols, rows)
        term.open_popup()
        term.send(b"\x1br", 1.5)  # Alt+R
        check(f"{cols}x{rows}: the line told to the session, its keys", "Enter send · Esc back" in term.text(), term.text())
        check(f"{cols}x{rows}:   its hint never cut", not CUT.search(term.text()) and "Ctrl+V picture" in term.text(), term.text())
        term.kill()
        term = None

    term = Term(160, 45)
    term.open_popup()
    term.send(b"\x1bc", 1.5)  # Alt+C: the chat about the question, text only
    check("the chat: no picture in its hint", "Ctrl+V picture" not in term.text() and "Alt+Enter new line" in term.text(), term.text())
    clipboard("image/png\n", PICTURE)
    term.send(b"\x16", 0.3)
    check("     a picture pasted there: told it takes text only", term.wait_for("takes text only", 10) and "[Image #" not in term.text(), term.text())
    term.send(b"\x1b", 1)

    term.send(b"\x1br", 1.5)
    clipboard("")
    term.send(b"\x16", 0.3)
    check("an empty clipboard: told", term.wait_for("the clipboard is empty", 10), term.text())
    clipboard("image/png\n", PICTURE)
    term.send(b"\x16", 0.3)
    check("a picture pasted in the line: a block in the popup", term.wait_for("[Image #1]", 15), term.text())
    term.send(b"\r", 1.5)
    told = mcp.text(call, 15)
    stored = f"{T}/data/attachments/{sid}/"
    check("     sent with the message, stored with the session asking", stored in told and ".png" in told, told[:600])

    # /clear in that line (3.21.2): the chat shown emptied, nothing told to the session, its turn and the rewrite under way untouched
    def read_log() -> str:
        with open(f"{T}/fake.log", encoding="utf-8") as log:
            return log.read()

    before, log, working = popup(), read_log(), state(sid)
    check("     the message in the chat of the popup", [m["role"] for m in before.get("chat", [])] == ["told"], json.dumps(before.get("chat")))
    term.send(b"/cle", 1.5)
    check("/clear completed there says what it does", "clears this view only" in term.text(), term.text())
    term.send(b"ar", 1)
    term.send(b"\r", 1.5)
    after = popup()
    check("/clear: the chat of the popup emptied", until(lambda: popup().get("chat") == [], 5), json.dumps(popup().get("chat")))
    check("     the same popup, still told, its answers kept", after.get("request_id") == before.get("request_id") and after.get("telling") is True
          and after.get("answers") == before.get("answers"), json.dumps(after)[:400])
    check("     nothing sent to the session: no message, no new conversation, its turn going on", read_log() == log and state(sid) == working, read_log()[len(log):])
    mcp.call("tools/call", {"name": "ask", "arguments": {"update": before.get("request_id"), "reply": "seen, same questions", "questions":
             [{"question": "Which of the savings do I apply?", "header": "Savings", "options": [{"label": "All"}, {"label": "None"}]}]}})
    check("     what comes after it is shown, what was cleared does not come back", until(lambda: [m["text"] for m in popup().get("chat", [])] == ["seen, same questions"], 10),
          json.dumps(popup().get("chat")))
    term.kill()
    term = Term(160, 45)
    term.open_popup()
    check("     the popup opened again: the same", "seen, same questions" in term.text() and "[Image #1]" not in term.text(), term.text())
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
