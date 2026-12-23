#!/usr/bin/env python3
# The tool ask with categories: a big set of questions sorted by theme, held to the sizes of the user per category, shown as a menu of the
# categories (each answered / partial / empty) answered in any order - Next goes into the next one not finished, the end of a category its
# review with Done (back to the menu), Submit from the menu its confirmation; the answers back to the agent by category, a question left told.
# The terminal draws the menu and goes through it with the keys (the showcase of the categories, a replica of the core).
# Usage: tests/ask/ask_categories.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The questions of an agent sorted in categories: their menu, their answers by category."""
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

T = tempfile.mkdtemp(prefix="xc-askcat-")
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

def question(text: str, *labels: str) -> dict:
    return {"question": text, "header": text[:10], "options": [{"label": label} for label in labels]}

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n[sessions]\nquestions_to_global = false\n'
                 f'[agent]\nquestion_count = 3\nquestion_categories = 3\n[commands]\nclaude = "{FAKE}"\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
until(lambda: os.path.exists(f"{T}/sock"), 10)
time.sleep(1)
mcp = None
term = None
try:
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "asker"})["data"]["id"]
    until(lambda: state(sid) == "idle", 10)
    ask({"cmd": "send", "session": sid, "text": "wait me"})  # a turn running: its agent calls the tool ask
    until(lambda: state(sid) == "working", 10)
    mcp = Mcp(sid)
    mcp.wait(mcp.call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}))
    tools = mcp.wait(mcp.call("tools/list", {})).get("result", {}).get("tools", [])
    schema = next((t for t in tools if t.get("name") == "ask"), {})
    check("the tool ask offers categories, its sizes told", "categories" in schema.get("inputSchema", {}).get("properties", {})
          and "3 categories per call" in schema.get("description", ""), schema.get("description", "")[-200:])

    # --- the sizes of the user: per category, and the categories of a call
    four = [{"name": f"C{n}", "questions": [question(f"Q{n}?", "a", "b")]} for n in range(4)]
    check("4 categories: refused, the limit told", "3 at most" in mcp.tool({"categories": four}) and popup() == {})
    big = [{"name": "Big", "questions": [question(f"B{n}?", "a", "b") for n in range(4)]}]
    check("4 questions in a category: refused, split it", "split it" in mcp.tool({"categories": big}) and popup() == {})
    both = mcp.tool({"questions": [question("X?", "a")], "categories": [{"name": "A", "questions": [question("Y?", "a")]}]})
    check("questions and categories: refused", "not both" in both)

    # --- 3 categories: 2 + 3 + 1 questions (8 in all, past 3 for a plain call)
    categories = [{"name": "Architecture", "description": "how it is built", "questions": [question("Language?", "C++", "Rust"), question("Build?", "CMake", "Meson")]},
                  {"name": "Interface", "questions": [question("Theme?", "Dark", "Light"), question("Font?", "Mono", "Sans"), question("Size?", "Small", "Big")]},
                  {"name": "Tests", "questions": [question("Framework?", "GTest", "Catch2")]}]
    call = mcp.call("tools/call", {"name": "ask", "arguments": {"categories": categories}})
    check("the popup: its menu first, the cursor on Next", until(lambda: popup().get("session") == sid, 10) and popup().get("menu") is True
          and popup().get("cursor") == 3 and len(popup().get("questions", [])) == 6, json.dumps(popup())[:300])
    q = popup().get("questions", [])
    check("     each question with its category, the first one with its description", [x.get("category") for x in q]
          == ["Architecture"] * 2 + ["Interface"] * 3 + ["Tests"] and q[0].get("category_about") == "how it is built", json.dumps(q)[:300])
    act("next")  # Next: the first category not finished
    check("Next: into the first category, its first question", popup().get("menu") is False and popup().get("index") == 0, json.dumps(popup())[:200])
    act("choose", option=1)
    act("next")
    act("choose", option=0)
    act("next")
    check("     its end: its review (not the one of all)", popup().get("review") is True and popup().get("whole") is False and popup().get("index") == 1,
          json.dumps(popup())[:200])
    act("next")  # Done
    check("     Done: back to the menu, the cursor on Next", popup().get("menu") is True and popup().get("cursor") == 3, json.dumps(popup())[:200])
    act("category", option=2)  # straight into Tests
    check("a category chosen in the menu", popup().get("index") == 5 and popup().get("menu") is False)
    act("back")
    check("     ← on its first question: the menu, the cursor on it", popup().get("menu") is True and popup().get("cursor") == 2, json.dumps(popup())[:200])
    act("category", option=1)
    act("choose", option=0)
    act("next")
    act("menu")  # left half answered
    check("the menu from a category: the cursor on it", popup().get("menu") is True and popup().get("cursor") == 1)
    for _ in range(4):  # past the last row: stays on Submit
        act("move", delta=1)
    check("     ↓ to Submit (past Next), never further", popup().get("cursor") == 4, str(popup().get("cursor")))
    act("next")
    check("Submit: its confirmation first", popup().get("confirm") is True and popup().get("cursor") == 0, json.dumps(popup())[:200])
    act("back")
    check("     ← : back to the menu, nothing sent", popup().get("confirm") is False and popup().get("menu") is True)
    act("submit")
    act("next")  # confirmed: sent with what is left
    result = mcp.wait(call, 10)
    said = "".join(c.get("text", "") for c in result.get("result", {}).get("content", []))
    check("sent: the answers by category, in order", said.find("[Architecture]") < said.find("[Interface]") < said.find("[Tests]")
          and '"Language?" = "Rust"' in said and '"Build?" = "CMake"' in said and '"Theme?" = "Dark"' in said, said[:400])
    check("     the questions left told", '"Font?" = (not answered)' in said and '"Framework?" = (not answered)' in said, said[:400])
    check("     the popup closed", until(lambda: popup() == {}, 5))

    # --- told to the session (Alt+R) from the menu: rewritten in place with categories (update), the menu kept, the answers carried
    call = mcp.call("tools/call", {"name": "ask", "arguments": {"categories": categories}})
    until(lambda: popup().get("menu") is True and popup().get("session") == sid, 10)
    act("category", option=0)
    act("choose", option=0)
    act("next")
    act("menu")
    act("tell", text="add a question about the coverage")
    result = mcp.wait(call, 10)
    said = "".join(c.get("text", "") for c in result.get("result", {}).get("content", []))
    asked = popup().get("request_id", "")
    check("told from the menu: its call returns it, the categories asked back", "the coverage" in said and asked in said and "in categories again" in said, said[:400])
    more = json.loads(json.dumps(categories))
    more[2]["questions"].append(question("Coverage?", "Yes", "No"))
    call = mcp.call("tools/call", {"name": "ask", "arguments": {"update": asked, "categories": more, "reply": "added the coverage"}})
    until(lambda: len(popup().get("questions", [])) == 7, 10)
    shown = popup()
    check("     rewritten in place: the menu kept, the new question in its category, the answer kept", shown.get("request_id") == asked and shown.get("menu") is True
          and shown.get("questions", [{}] * 7)[6].get("category") == "Tests" and shown.get("answers", {}).get("Language?") == "C++", json.dumps(shown)[:400])
    act("decline")
    result = mcp.wait(call, 10)
    check("     declined: its call told", result.get("result", {}).get("isError") is True and until(lambda: popup() == {}, 5), json.dumps(result)[:300])

    # --- the terminal: the menu drawn, the keys
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():  # the map of this computer asked at the start: no
        term.send(b"n", 1.5)
    ask({"cmd": "showcase", "what": "categories", "platform": "tty"})
    term.pump(3)
    if "Architecture" not in term.text():
        term.send(b"\x1bn", 1.5)  # Alt+N: the next session (the one asking)
    screen = term.text()
    check("terminal: the menu of the categories", "3 categories · 0/5 answered" in screen and "1. ○ Architecture" in screen and "0/2  empty" in screen
          and "how it is built" in screen and "› Next →" in screen and "Submit  (5 left)" in screen, screen[-1800:])
    term.send(b"\r", 1.2)  # Enter on Next: into Architecture
    screen = term.text()
    check("     Enter on Next: the first question of Architecture", "· Architecture  (1/2)" in screen and "Which language for the core" in screen
          and "← the menu" in screen and "Esc the menu" in screen, screen[-1500:])
    term.send(b"1", 1.2)  # answered: its next question
    check("     a choice: the next question of the category", "Which build system" in term.text() and "(2/2)" in term.text(), term.text()[-1200:])
    term.send(b"\x1b", 1.2)  # Esc: back to the menu, the category half answered
    screen = term.text()
    check("     Esc: the menu, the category partial", "1. ◐ Architecture" in screen and "1/2  partial" in screen and "1/5 answered" in screen, screen[-1800:])
    term.send(b"\x1b[B", 0.6)  # from Architecture (the cursor where we came from)... down to Submit
    for _ in range(4):
        term.send(b"\x1b[B", 0.4)
    term.send(b"\r", 1.2)  # Submit: its confirmation
    screen = term.text()
    check("     Submit: the confirmation, what is left listed", "Submit with questions left?" in screen and "◐ Architecture: 1/2 answered" in screen
          and "○ Interface: empty" in screen and "2. Cancel (Esc)" in screen, screen[-1800:])
    term.send(b"\x1b", 1.2)  # Cancel: the menu, nothing sent
    check("     Esc: cancelled, the menu back", "Submit with questions left?" not in term.text() and "◐ Architecture" in term.text(), term.text()[-1200:])
    term.send(b"3", 1.2)  # the third category: its single question
    term.send(b"1", 1.2)  # answered: back to the menu (no review for one question)
    check("     a category of one question: answered, the menu", "3. ✓ Other" in term.text() and "1/1  answered" in term.text(), term.text()[-1500:])
    term.send(b"\x1bc", 1.2)  # Alt+C on the menu: the chat about them
    check("     Alt+C on the menu: the chat", "chat ›" in term.text(), term.text()[-1200:])
    check("the interface runs", term.alive())
    check("the core alive", core.poll() is None)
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
