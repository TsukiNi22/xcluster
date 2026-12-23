#!/usr/bin/env python3
# The code mode of the MCP of the global session: execute (one Python script calls xcluster's tools - xc - and the custom servers -
# call, pmap -, only what it prints comes back), search_tools; the setting applied at once (its tool list refreshed: list_changed, the
# switch told by the next answer, execute refused once off); auto learned from the profile of its calls (turned on by heavy turns,
# off again when the scripts save too little); the tools called alone and small kept direct.
# Usage: tests/agent/code_mode.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The code mode of the MCP."""
import json
import os
import select
import subprocess
import sys
import time

sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

HERE = os.path.dirname(os.path.abspath(__file__))
c = Core("code-mode", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n[mcp]\ncode_mode = "auto"\n', "fake_claude.py")
SERVERS = {"fakesrv": {"type": "stdio", "command": sys.executable, "args": [os.path.join(HERE, "..", "harness", "fake_mcp_server.py")]}}

class Mcp:
    """xcluster mcp as the global session runs it: JSON-RPC lines on its stdin / stdout, its notifications kept."""

    def __init__(self) -> None:
        env = dict(c.env, XCLUSTER_CODE_SERVERS=json.dumps(SERVERS))
        self.proc = subprocess.Popen([fake_harness.BIN, "mcp"], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, cwd=c.T)
        self.buffer = b""
        self.n = 0
        self.notes: list = []

    def rpc(self, method: str, params: dict, seconds: float = 60) -> dict:
        self.n += 1
        assert self.proc.stdin is not None and self.proc.stdout is not None
        self.proc.stdin.write((json.dumps({"jsonrpc": "2.0", "id": self.n, "method": method, "params": params}) + "\n").encode())
        self.proc.stdin.flush()
        end = time.time() + seconds
        while time.time() < end:
            found = self.read()
            if found is not None:
                return found
            if select.select([self.proc.stdout], [], [], 0.1)[0]:
                self.buffer += os.read(self.proc.stdout.fileno(), 1 << 20)
        return {}

    def read(self) -> dict | None:
        while b"\n" in self.buffer:
            line, self.buffer = self.buffer.split(b"\n", 1)
            message = json.loads(line)
            if "id" not in message:
                self.notes.append(message.get("method"))
            elif message.get("id") == self.n:
                return message.get("result", {})
        return None

    def pump(self, seconds: float) -> None:
        end = time.time() + seconds
        while time.time() < end:
            assert self.proc.stdout is not None
            if select.select([self.proc.stdout], [], [], 0.1)[0]:
                self.buffer += os.read(self.proc.stdout.fileno(), 1 << 20)
            self.read()

    def changed(self, seconds: float = 10) -> bool:
        before = self.notes.count("notifications/tools/list_changed")
        end = time.time() + seconds
        while time.time() < end and self.notes.count("notifications/tools/list_changed") == before:
            self.pump(0.3)
        return self.notes.count("notifications/tools/list_changed") > before

    def names(self) -> list:
        return [tool["name"] for tool in self.rpc("tools/list", {}).get("tools", [])]

    def tool(self, name: str, arguments: dict) -> tuple:
        result = self.rpc("tools/call", {"name": name, "arguments": arguments})
        return [block.get("text", "") for block in result.get("content", [])], result.get("isError", False)

def mode() -> dict:
    return c.ask({"cmd": "code_mode", "report": True}).get("data") or {}

def setting(value: str) -> None:
    c.ask({"cmd": "settings_set", "section": "mcp", "key": "code_mode", "value": value})

try:
    c.start("--no-global")
    sid = c.spawn("one", "hello")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20)
    mcp = Mcp()
    init = mcp.rpc("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}})
    check("the client is told when the tools change (listChanged)", init.get("capabilities", {}).get("tools", {}).get("listChanged") is True, json.dumps(init)[:200])
    names = mcp.names()
    check("auto, nothing learned: every tool direct, execute and search_tools too", "execute" in names and "search_tools" in names and "session_transcript" in names, str(len(names)))

    script = ('s = xc("session_list")\nprint("sessions", len(s))\nr = pmap("fakesrv", "echo", [dict(text=str(i)) for i in range(3)])\nprint(r)\n'
              'print("big", len(call("fakesrv", "big")))\nprint("tools", len(tools()) > 40)\n')
    out, error = mcp.tool("execute", {"code": script})
    check("execute: xc, pmap and call on a custom server, only what it prints", not error and "sessions 1" in out[0] and "['echo:0', 'echo:1', 'echo:2']" in out[0]
          and "big 20000" in out[0] and "tools True" in out[0], str(out)[:400])
    check("     what it did, in a block of its own", len(out) == 2 and "5 calls" in out[1] and "fakesrv 4" in out[1] and "read by the script" in out[1], str(out[-1:])[:300])
    out, error = mcp.tool("execute", {"code": "print('before')\n1 / 0\n"})
    check("     a failing script: its traceback, an error", error and "before" in out[0] and "ZeroDivisionError" in out[0], str(out)[:300])
    out, _ = mcp.tool("search_tools", {"query": "transcript"})
    check("search_tools: the matching tools with their arguments", "xcluster.session_transcript(" in out[0] and "code mode: off" in out[0], out[0][:300])
    out, _ = mcp.tool("search_tools", {"server": "fakesrv", "detail": True})
    check("     a custom server: its tools", "fakesrv.echo(text)" in out[0] and "fakesrv.big()" in out[0] and '"properties"' in out[0], out[0][:300])

    setting("on")
    check("on in the settings: the client told at once (list_changed)", mcp.changed(), str(mcp.notes))
    out, _ = mcp.tool("session_list", {})
    check("     a direct call still answers, the switch told with it", len(out) >= 2 and "code mode is on now" in out[-1] and "execute" in out[-1], str(out[-1:])[:300])
    names = mcp.names()
    check("     its list: execute, search_tools and the tools kept direct", "execute" in names and "session_send" in names and "session_transcript" not in names and len(names) < 20, str(names))
    setting("off")
    check("off: told again", mcp.changed(), str(mcp.notes))
    out, error = mcp.tool("execute", {"code": "print(1)"})
    check("     execute refused, why said", error and "off in the settings" in out[0], str(out)[:300])
    names = mcp.names()
    check("     every tool direct, no execute", "execute" not in names and "session_transcript" in names, str(len(names)))

    setting("auto")
    mcp.changed()
    for turn in range(8):  # heavy turns: 4 calls of 2k tokens each
        for k in range(4):
            c.ask({"cmd": "code_mode_record", "tool": "session_transcript", "tokens": 2000, "close": k == 3})
    m = mode()
    check("auto: heavy turns turn the code mode on, why said", m.get("mode") == "code" and "3+ calls" in m.get("reason", ""), json.dumps(m)[:400])
    check("     its server follows (list_changed)", mcp.changed(), str(mcp.notes))
    for turn in range(8):  # scripts that save nothing, a small call alone each turn
        if turn < 5:
            c.ask({"cmd": "code_mode_record", "tool": "execute", "calls": 1, "tokens": 100, "printed": 100, "script": 50})
        c.ask({"cmd": "code_mode_record", "tool": "cluster_info", "tokens": 200, "close": True})
    m = mode()
    check("     scripts that save too little: back to direct", m.get("mode") == "direct" and "not worth it" in m.get("reason", ""), json.dumps(m)[:400])
    check("     a tool called alone and small: kept direct", "cluster_info" in m.get("direct", []), json.dumps(m.get("direct")))
    check("     the profile: each tool, the scripts", any(t.get("tool") == "session_transcript" for t in m.get("profile", {}).get("tools", [])) and m["profile"]["scripts"]["n"] >= 5, json.dumps(m.get("profile"))[:400])
    on_disk = json.load(open(f"{c.T}/data/code-mode.json", encoding="utf-8"))
    check("     kept on disk", on_disk.get("auto") == "direct" and "cluster_info" in on_disk.get("tools", {}), json.dumps(on_disk)[:300])
    mcp.proc.kill()
finally:
    c.clean()
fake_harness.finish()
