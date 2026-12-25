#!/usr/bin/env python3
# The questions of an agent across a restart of the core (an update, a crash): kept in asks.json with what the popup holds, open again once
# their session runs, as they were (the answer given, the text typed on Other); answered, their answers go to the session as a prompt (its
# call of ask died with the agent), never asked again; the same questions asked again by a new call go on in that popup and the call gets them.
# Usage: tests/ask/ask_restart.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The questions of the tool ask kept over a restart of the core."""
import json
import os
import select
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from typing import Callable
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-askrestart-")
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_") and k not in ("MCP_TOOL_TIMEOUT", "CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", XCLUSTER_DISCOVERY_PORT=str(35500 + os.getpid() % 1500))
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

class Mcp:
    """xcluster mcp as a sub-session runs it: JSON-RPC lines on its stdin / stdout."""

    def __init__(self, session: str):
        self.proc = subprocess.Popen([BIN, "mcp"], env=dict(ENV, XCLUSTER_SESSION=session, XCLUSTER_MCP_PROGRESS_SECONDS="1"), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.DEVNULL, cwd=T)
        assert self.proc.stdin is not None and self.proc.stdout is not None
        self.stdin = self.proc.stdin
        self.stdout = self.proc.stdout
        self.buffer = b""
        self.n = 0
        self.notes: list = []  # the notifications read (progress...)

    def send(self, message: dict) -> None:
        self.stdin.write((json.dumps(message) + "\n").encode())
        self.stdin.flush()

    def call(self, method: str, params: dict) -> int:
        self.n += 1
        self.send({"jsonrpc": "2.0", "id": self.n, "method": method, "params": params})
        return self.n

    def wait(self, rid: int, seconds: float = 10) -> dict:
        end = time.time() + seconds
        while time.time() < end:
            while b"\n" in self.buffer:
                line, self.buffer = self.buffer.split(b"\n", 1)
                message = json.loads(line)
                if message.get("id") == rid:
                    return message
                if "method" in message:
                    self.notes.append(message)
            if select.select([self.stdout], [], [], 0.1)[0]:
                chunk = os.read(self.stdout.fileno(), 65536)
                if not chunk:
                    break
                self.buffer += chunk
        return {}

def text(answer: dict) -> str:
    return "".join(c.get("text", "") for c in answer.get("result", {}).get("content", []))

def pending(sid: str) -> list:
    return [p for p in ask({"cmd": "status", "session": sid}).get("data", {}).get("permissions", []) if p.get("request_id", "").startswith("core-ask-")]

def until(test: Callable[[], bool], seconds: float = 8) -> bool:
    end = time.time() + seconds
    while time.time() < end:
        if test():
            return True
        time.sleep(0.1)
    return False

def question(n: int, options: int) -> dict:
    return {"question": f"Question {n}?", "header": f"Q{n}", "options": [{"label": f"Option {k}", "preview": f"# Preview {k}"} for k in range(options)]}

def popup() -> dict:
    try:
        return ask({"cmd": "ask"}).get("data") or {}
    except OSError:
        return {}

def prompts() -> list:
    return [line for line in open(f"{T}/fake.log", encoding="utf-8") if line.startswith("PROMPT")]

def serve() -> subprocess.Popen:
    process = subprocess.Popen([BIN, "serve", "--no-global", "--restore"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
    until(lambda: os.path.exists(f"{T}/sock"), 10)
    time.sleep(1)
    return process

def stop(process: subprocess.Popen) -> None:
    process.terminate()
    try:
        process.wait(20)
    except subprocess.TimeoutExpired:
        process.kill()
    until(lambda: not os.path.exists(f"{T}/sock"), 5)

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[agent]\nquestions = "xcluster"\n[commands]\nclaude = "{FAKE}"\n')
core = serve()
mcp = None
try:
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "asker"})["data"]["id"]
    time.sleep(1)
    mcp = Mcp(sid)
    mcp.wait(mcp.call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}))
    mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 3), question(2, 3)]}})
    check("the question opened", until(lambda: len(pending(sid)) == 1 and popup().get("session") == sid), json.dumps(pending(sid)))
    rid = pending(sid)[0]["request_id"] if pending(sid) else ""
    ask({"cmd": "ask", "action": "choose", "option": 1})
    ask({"cmd": "ask", "action": "next"})
    ask({"cmd": "ask", "action": "choose", "option": 3})
    ask({"cmd": "ask", "action": "other", "text": "half written"})
    state = popup()
    check("     the first answered, the second being written", state.get("answers") == {"Question 1?": "Option 1"} and state.get("index") == 1
          and state.get("other") == "half written", json.dumps(state)[:300])
    kept = lambda: json.load(open(f"{T}/data/asks.json", encoding="utf-8")) if os.path.exists(f"{T}/data/asks.json") else {}
    check("kept in asks.json with its popup", until(lambda: "half written" in json.dumps(kept()), 5), json.dumps(kept())[:300])

    # --- the core stopped (an update): the agent and its call gone with it, the question kept
    mcp.proc.kill()
    mcp = None
    stop(core)
    check("     still kept once the core stopped", "half written" in json.dumps(kept()) and rid in json.dumps(kept()), json.dumps(kept())[:300])
    core = serve()
    check("restarted: the question open again in its session, the same request", until(lambda: [p.get("request_id") for p in pending(sid)] == [rid], 20),
          json.dumps(pending(sid)))
    check("     its popup as it was: the answer given, the text typed", until(lambda: popup().get("answers") == {"Question 1?": "Option 1"}, 5)
          and popup().get("index") == 1 and popup().get("other") == "half written", json.dumps(popup())[:300])
    before = len(prompts())
    ask({"cmd": "ask", "action": "other", "text": "my final words"})
    ask({"cmd": "ask", "action": "next"})  # the review (two questions)
    ask({"cmd": "ask", "action": "next"})  # sent
    check("answered: the popup closed", until(lambda: not pending(sid), 5), json.dumps(pending(sid)))
    check("     its answers sent to the session as a prompt (its call died), never asked again",
          until(lambda: any("xcluster restarted while you were asking" in p and "Option 1" in p and "my final words" in p for p in prompts()[before:]), 10),
          "".join(prompts()[before:])[-400:])
    check("     asks.json emptied", until(lambda: not os.path.exists(f"{T}/data/asks.json"), 5), json.dumps(kept())[:200])

    # --- asked again by a new call after a restart: that popup goes on, the call gets the answers, no prompt
    until(lambda: ask({"cmd": "status", "session": sid}).get("data", {}).get("state") == "idle", 10)
    mcp = Mcp(sid)
    mcp.wait(mcp.call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}))
    mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(3, 2)]}})
    until(lambda: len(pending(sid)) == 1 and popup().get("session") == sid)
    ask({"cmd": "ask", "action": "choose", "option": 2})
    ask({"cmd": "ask", "action": "other", "text": "kept text"})
    until(lambda: "kept text" in json.dumps(kept()), 5)
    mcp.proc.kill()
    mcp = None
    stop(core)
    core = serve()
    until(lambda: len(pending(sid)) == 1, 20)
    check("restarted again: the popup back as it was", until(lambda: popup().get("other") == "kept text", 5), json.dumps(popup())[:300])
    before = len(prompts())
    mcp = Mcp(sid)
    mcp.wait(mcp.call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}))
    again = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(3, 2)]}})
    check("     asked again by the agent: the same popup, its text kept", until(lambda: len(pending(sid)) == 1 and popup().get("other") == "kept text", 5),
          json.dumps(popup())[:300])
    ask({"cmd": "ask", "action": "next"})
    result = mcp.wait(again, 30)  # a loaded machine: the answer may take a while
    check("     the new call gets the answer, no prompt sent", "kept text" in text(result) and not any("xcluster restarted" in p for p in prompts()[before:]),
          json.dumps(result)[:300])
finally:
    if mcp is not None:
        mcp.proc.kill()
    core.terminate()
    try:
        core.wait(10)
    except subprocess.TimeoutExpired:
        core.kill()
    stop_instance(T)
    shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if failed else 0)
