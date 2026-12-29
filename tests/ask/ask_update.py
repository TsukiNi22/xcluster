#!/usr/bin/env python3
# The questions of an agent when an update switches: never asked again, never refused. AskUserQuestion: answered no with why and its turn
# stopped at once (the interrupt of the answer), its popup open again as a question of xcluster with what was chosen and typed, over the restart
# too; answered, its answers go to the session as a prompt. The tool ask: its call returns that the question stays open, the popup untouched;
# answered while the update waits, its answers held and sent after it. All for an update that can not hand the agents over (hold_cut): handed over,
# their requests simply stay (tests/app/update_live.py).
# Usage: tests/ask/ask_update.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The questions of the agents kept open over an update."""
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

T = tempfile.mkdtemp(prefix="xc-askupdate-")
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude_ask.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_") and k not in ("MCP_TOOL_TIMEOUT", "CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", XCLUSTER_TEST="1", XCLUSTER_DISCOVERY_PORT=str(35500 + (os.getpid() + 7) % 1500))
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

def log() -> list:
    return open(f"{T}/fake.log", encoding="utf-8").read().splitlines()

def held() -> str:
    return open(f"{T}/data/held.json", encoding="utf-8").read() if os.path.exists(f"{T}/data/held.json") else ""

def state(sid: str) -> str:
    return ask({"cmd": "status", "session": sid}).get("data", {}).get("state", "")

def serve() -> subprocess.Popen:
    process = subprocess.Popen([BIN, "serve", "--no-global", "--restore"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
    until(lambda: os.path.exists(f"{T}/sock"), 60)
    time.sleep(1)
    return process

def stop(process: subprocess.Popen) -> None:
    process.terminate()
    try:
        process.wait(20)
    except subprocess.TimeoutExpired:
        process.kill()
    until(lambda: not os.path.exists(f"{T}/sock"), 5)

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

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n')
core = serve()
mcp = None
try:
    # --- AskUserQuestion of claude, half answered, when the update switches
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "asker"})["data"]["id"]
    until(lambda: state(sid) == "idle", 10)
    ask({"cmd": "send", "session": sid, "text": "ask me which colour"})
    check("AskUserQuestion: its popup", until(lambda: popup().get("session") == sid, 10), json.dumps(popup())[:300])
    ask({"cmd": "ask", "action": "choose", "option": 2})
    ask({"cmd": "ask", "action": "other", "text": "half written"})
    until(lambda: popup().get("other") == "half written", 5)
    done = ask({"cmd": "upgrade", "action": "hold_cut"})
    answer = lambda: [line for line in log() if '"control_response"' in line and '"deny"' in line]
    check("the update: answered no with why, its turn stopped by the answer", until(lambda: answer() != [], 5) and '"interrupt":true' in answer()[-1].replace(" ", "")
          and "stay open in the user's popup" in answer()[-1] and "do not ask them again" in answer()[-1], json.dumps(done) + " " + "\n".join(log()[-3:])[-500:])
    check("     never told to ask it again", "ask it again" not in held() and not any("interrupt" in line and "control_request" in line for line in log()), held()[:300])
    check("     its popup open again at once, as it was", until(lambda: popup().get("session") == sid and popup().get("request_id", "").startswith("core-ask-")
          and popup().get("other") == "half written", 8), json.dumps(popup())[:300])
    check("     its session no longer holds the update back", until(lambda: state(sid) in ("idle", "waiting"), 5), state(sid))

    # --- the switch: the core stopped and started again, the popup the same
    stop(core)
    kept = json.load(open(f"{T}/data/asks.json", encoding="utf-8")) if os.path.exists(f"{T}/data/asks.json") else {}
    check("kept in asks.json over the switch, with its popup", "half written" in json.dumps(kept) and "Which colour" in json.dumps(kept), json.dumps(kept)[:300])
    core = serve()
    check("     the new version: its popup back as it was", until(lambda: popup().get("session") == sid and popup().get("other") == "half written", 20),
          json.dumps(popup())[:300])
    before = len(log())
    ask({"cmd": "ask", "action": "other", "text": "my final colour"})
    ask({"cmd": "ask", "action": "next"})
    sent = lambda: [line for line in log()[before:] if line.startswith("PROMPT") and "my final colour" in line]
    check("answered: its answers to the session as a prompt, never asked again", until(lambda: sent() != [], 10) and "do not ask them again" in sent()[-1],
          "\n".join(log()[before:])[-500:])
    check("     the held prompt of the update: none about the question", not any("ask it again" in line for line in log()), "\n".join(log())[-400:])

    # --- the tool ask of xcluster: its call returns that the question stays open; answered while the update waits: held, sent after it
    ask({"cmd": "upgrade", "action": "release"})
    until(lambda: state(sid) == "idle", 10)
    ask({"cmd": "send", "session": sid, "text": "wait me"})  # a turn running: its agent calls the tool ask
    until(lambda: state(sid) == "working", 10)
    mcp = Mcp(sid)
    mcp.wait(mcp.call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}))
    call = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [{"question": "Which name?", "header": "Name", "options": [{"label": "Ada"}, {"label": "Bob"}]}]}})
    check("the tool ask: its popup", until(lambda: popup().get("session") == sid and "Which name?" in json.dumps(popup().get("questions")), 10), json.dumps(popup())[:300])
    rid = popup().get("request_id", "")
    ask({"cmd": "ask", "action": "choose", "option": 1})
    ask({"cmd": "upgrade", "action": "hold_cut"})
    result = mcp.wait(call, 10)
    said = "".join(c.get("text", "") for c in result.get("result", {}).get("content", []))
    check("     the update: its call told the question stays open", "stay open in the user's popup" in said and "do not ask them again" in said, json.dumps(result)[:300])
    check("     the popup untouched", popup().get("request_id") == rid and popup().get("cursor") == 1, json.dumps(popup())[:300])
    before = len(log())
    ask({"cmd": "ask", "action": "next"})
    check("     answered during the update: its answers held for after it", until(lambda: "Bob" in held() and "do not ask them again" in held(), 5), held()[:300])
    ask({"cmd": "upgrade", "action": "release"})
    check("     after it: sent to the session", until(lambda: any(line.startswith("PROMPT") and "Bob" in line for line in log()[before:]), 10),
          "\n".join(log()[before:])[-400:])
    check("the core alive", core.poll() is None)
finally:
    if mcp is not None:
        mcp.proc.kill()
    core.terminate()
    try:
        core.wait(10)
    except subprocess.TimeoutExpired:
        core.kill()
    shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if failed else 0)
