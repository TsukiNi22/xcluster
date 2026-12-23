#!/usr/bin/env python3
# An interrupt always ends. A question of the tool ask put on hold by an update, its turn over, then answered: the session idle, never working
# with no turn (the update waited for it for ever). A turn the agent never ends: idle after a few seconds, one line for six presses, its queue
# sent; an agent that answers nothing: stopped by a second interrupt, started again by the next prompt.
# Usage: tests/session/interrupt_stuck.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Interrupts that always end, and no update waiting for a turn that is over."""
import json
import os
import select
import subprocess
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import BIN, Core, check, finish

c = Core("interrupt", '[commands]\nclaude = "{AGENT}"\n[ui]\nnotify = false\nmachine_days = 0\n', "fake_claude_ask.py", env={"XCLUSTER_TEST": "1"})

class Mcp:
    """xcluster mcp as a session runs it: JSON-RPC lines on its stdin / stdout."""

    def __init__(self, session: str):
        self.proc = subprocess.Popen([BIN, "mcp"], env=dict(c.env, XCLUSTER_SESSION=session, XCLUSTER_MCP_PROGRESS_SECONDS="1"), stdin=subprocess.PIPE,
                                     stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, cwd=c.T)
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

def state(sid: str) -> str:
    return (c.ask({"cmd": "status", "session": sid}).get("data") or {}).get("state", "")

def popup() -> dict:
    return c.ask({"cmd": "ask"}).get("data") or {}

def press(sid: str, times: int = 1) -> None:
    for _ in range(times):
        c.ask({"cmd": "interrupt", "session": sid})

def lines(sid: str, what: str) -> int:
    return sum(what in json.loads(line).get("text", "") for line in c.session_log(sid).splitlines())

c.start("--no-global")
mcp = None
try:
    sid = c.spawn("asker")
    c.wait(lambda: state(sid) == "idle", 10)

    # --- the case seen: the tool ask put on hold by an update, the turn over, then the answer
    c.ask({"cmd": "send", "session": sid, "text": "wait me"})
    c.wait(lambda: state(sid) == "working", 10)
    mcp = Mcp(sid)
    mcp.wait(mcp.call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}))
    call = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [{"question": "Run it again?", "header": "Check", "options": [{"label": "yes"}, {"label": "no"}]}]}})
    check("the tool ask: its popup", c.wait(lambda: popup().get("session") == sid, 10), json.dumps(popup())[:300])
    c.ask({"cmd": "upgrade", "action": "hold"})
    check("the update: its call returns", bool(mcp.wait(call, 10)))
    check("its turn over, its question open: waiting for the user", c.wait(lambda: lines(sid, "waited") > 0 and state(sid) == "permission", 12), state(sid))
    press(sid)
    check("interrupted while it waits after its turn: idle, the question kept", c.wait(lambda: state(sid) == "idle", 3) and popup().get("session") == sid
          and lines(sid, "its question stays open") == 1, f"{state(sid)} {json.dumps(popup())[:200]}")
    c.ask({"cmd": "ask", "action": "choose", "option": 1})
    c.ask({"cmd": "ask", "action": "next"})
    time.sleep(1.5)
    check("answered after its turn: idle, never working with no turn", state(sid) == "idle", state(sid))
    c.ask({"cmd": "upgrade", "action": "release"})
    check("after the update: the answer sent, its turn over", c.wait(lambda: any("do not ask them again" in p for p in c.prompts()), 10)
          and c.wait(lambda: state(sid) == "idle", 10), state(sid))

    # the same without the interrupt: the answer alone never leaves it working
    c.ask({"cmd": "send", "session": sid, "text": "wait me"})
    c.wait(lambda: state(sid) == "working", 10)
    call = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [{"question": "Again?", "header": "Check", "options": [{"label": "yes"}, {"label": "no"}]}]}})
    c.wait(lambda: popup().get("session") == sid, 10)
    c.ask({"cmd": "upgrade", "action": "hold"})
    mcp.wait(call, 10)
    c.wait(lambda: state(sid) == "permission", 12)
    c.ask({"cmd": "ask", "action": "choose", "option": 1})
    c.ask({"cmd": "ask", "action": "next"})
    check("answered on a turn over: idle at once", c.wait(lambda: state(sid) == "idle", 3), state(sid))
    c.ask({"cmd": "upgrade", "action": "release"})
    c.wait(lambda: state(sid) == "idle", 10)

    # --- a turn the agent ends never: the interrupt answered, no end of turn
    before = lines(sid, "interrupted")
    c.ask({"cmd": "send", "session": sid, "text": "swallow me"})
    c.wait(lambda: state(sid) == "working" and any("swallow me" in p for p in c.prompts()), 10)
    c.ask({"cmd": "send", "session": sid, "text": "queued after it"})
    press(sid, 6)
    check("six presses: one line", lines(sid, "interrupted") == before + 1, c.session_log(sid)[-600:])
    check("no end of turn: idle after a few seconds, told why", c.wait(lambda: lines(sid, "the agent ended no turn") == 1, 9), c.session_log(sid)[-600:])
    check("     its queued prompt sent", c.wait(lambda: any("queued after it" in p for p in c.prompts()) and state(sid) == "idle", 10), state(sid))

    # --- an agent that answers nothing: idle, then stopped by a second interrupt, started again by the next prompt
    c.ask({"cmd": "send", "session": sid, "text": "deaf me"})
    c.wait(lambda: any("deaf me" in p for p in c.prompts()), 10)
    press(sid, 2)
    check("no answer at all: idle, the next step said", c.wait(lambda: lines(sid, "interrupt once more to stop its agent") == 1, 9) and state(sid) == "idle",
          c.session_log(sid)[-600:])
    press(sid)
    check("interrupted again: its agent stopped, no error", c.wait(lambda: lines(sid, "agent stopped: it did not take the interrupt") == 1, 5)
          and c.wait(lambda: state(sid) == "idle", 5), f"{state(sid)} {c.session_log(sid)[-600:]}")
    time.sleep(1)
    c.ask({"cmd": "send", "session": sid, "text": "are you back"})
    check("the next prompt: started again, answered", c.wait(lambda: any("are you back" in p for p in c.prompts()) and state(sid) == "idle", 15), state(sid))
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    if mcp is not None:
        mcp.proc.kill()
    if c.core is not None:
        c.core.terminate()
        try:
            c.core.wait(10)
        except subprocess.TimeoutExpired:
            c.core.kill()
finish()
