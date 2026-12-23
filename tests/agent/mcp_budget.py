#!/usr/bin/env python3
# The answers of xcluster's MCP kept small for the model that reads them: a budget (from what is left of the caller's context, 6k
# tokens when unknown; answer_tokens, full: true), the biggest lists shortened (the end of a transcript kept), the longest texts
# cut, a notice in a block of its own (the data stays JSON); transcript / messages / search narrowed (query, kinds, from / count,
# max_chars, limit); session_list in short (detail: true for every field); summarize and session_context summarize: a small model; the
# tool texts of tools/list in their budget (~20k tokens).
# Usage: tests/agent/mcp_budget.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The answers of the MCP kept in a budget."""
import json
import os
import select
import subprocess
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

REPLY = "lorem ipsum " * 250  # 3000 characters each answer
c = Core("mcp-budget", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py",
         env={"FAKE_CLAUDE_REPLY": REPLY, "FAKE_ONESHOT": "gist"})

class Mcp:
    """xcluster mcp as the global session runs it: JSON-RPC lines on its stdin / stdout."""

    def __init__(self) -> None:
        self.proc = subprocess.Popen([fake_harness.BIN, "mcp"], env=c.env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, cwd=c.T)
        self.buffer = b""
        self.n = 0

    def tool(self, name: str, arguments: dict, seconds: float = 30) -> list:
        self.n += 1
        assert self.proc.stdin is not None and self.proc.stdout is not None
        self.proc.stdin.write((json.dumps({"jsonrpc": "2.0", "id": self.n, "method": "tools/call", "params": {"name": name, "arguments": arguments}}) + "\n").encode())
        self.proc.stdin.flush()
        end = time.time() + seconds
        while time.time() < end:
            while b"\n" in self.buffer:
                line, self.buffer = self.buffer.split(b"\n", 1)
                message = json.loads(line)
                if message.get("id") == self.n:
                    return [block.get("text", "") for block in message.get("result", {}).get("content", [])]
            if select.select([self.proc.stdout], [], [], 0.1)[0]:
                self.buffer += os.read(self.proc.stdout.fileno(), 1 << 20)
        return []

def tools_size() -> tuple:
    """tools/list as the global session reads it: (tools, json characters)."""
    out = subprocess.run([fake_harness.BIN, "mcp"], env={**c.env, "XCLUSTER_SOCKET": f"{c.T}/none"}, cwd=c.T, capture_output=True, timeout=30,
                         input=(json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/list"}) + "\n").encode()).stdout.decode()
    for line in out.splitlines():
        try:
            message = json.loads(line)
        except ValueError:
            continue
        if message.get("id") == 1:
            tools = message.get("result", {}).get("tools", [])
            return len(tools), len(json.dumps(tools))
    return 0, 0

try:
    count, chars = tools_size()
    print(f"     tools/list: {count} tools, {chars} json chars, ~{chars / 3.6:.0f} tokens", flush=True)
    check("the tool texts in their budget (3.12.0: ~20k tokens at most)", count > 50 and chars <= 72000, f"{count} tools, {chars} chars")
    c.start("--no-global")
    sid = c.spawn("big", "turn 0")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20)
    for k in range(1, 16):
        c.ask({"cmd": "send", "session": sid, "text": f"turn {k}" + (" find the needle here" if k == 7 else "")})
        c.wait(lambda: len(c.prompts()) > k and c.listed(sid).get("state") == "idle", 20, 0.1)
    mcp = Mcp()
    whole = mcp.tool("session_transcript", {"session": sid, "count": 500, "max_chars": 0})
    data = json.loads(whole[0]) if whole else {}
    check("a big answer cut to its budget (~6k tokens)", len(whole) == 2 and len(whole[0]) <= 24000 and whole[1].startswith("[cut by xcluster"), str([len(b) for b in whole]))
    check("     still JSON, the end of the transcript kept", bool(data.get("entries")) and data["entries"][-1].get("index") == data.get("total", 0) - 1
          and len(data["entries"]) < data.get("total", 0), json.dumps(data)[:300])
    check("     told how to ask for less", "query, kinds, from / count, max_chars" in whole[1] and "full: true" in whole[1], whole[1][:300] if len(whole) > 1 else "")
    found = json.loads((mcp.tool("session_transcript", {"session": sid, "query": "NEEDLE here"}) or ["{}"])[0])
    check("transcript: query (every word, any case)", found.get("matched") == 1 and "needle" in found["entries"][0].get("text", ""), json.dumps(found)[:300])
    kinds = json.loads((mcp.tool("session_transcript", {"session": sid, "kinds": "user", "count": 3}) or ["{}"])[0])
    check("     kinds and count", len(kinds.get("entries", [])) == 3 and all(e.get("kind") == "user" for e in kinds["entries"]), json.dumps(kinds)[:300])
    short = json.loads((mcp.tool("session_transcript", {"session": sid, "kinds": "assistant", "count": 2}) or ["{}"])[0])
    check("     each text cut at 2000 characters by default", all("max_chars 0 for the whole" in e.get("text", "") for e in short.get("entries", [])) and short.get("entries"), json.dumps(short)[:300])
    full = mcp.tool("session_transcript", {"session": sid, "count": 500, "max_chars": 0, "full": True})
    check("full: true - the whole answer", len(full) >= 1 and len(full[0]) > 40000 and not full[0].startswith("[cut"), str([len(b) for b in full]))
    small = mcp.tool("session_transcript", {"session": sid, "count": 500, "answer_tokens": 1000})
    check("answer_tokens: its own budget", len(small) == 2 and len(small[0]) <= 4000, str([len(b) for b in small]))
    listed = json.loads((mcp.tool("session_list", {}) or ["[]"])[0])
    detailed = json.loads((mcp.tool("session_list", {"detail": True}) or ["[]"])[0])
    check("session_list in short", listed and "where" not in listed[0] and listed[0].get("name") == "big" and isinstance(listed[0].get("tokens"), int), json.dumps(listed)[:300])
    check("     detail: true - every field", detailed and "where" in detailed[0], json.dumps(detailed)[:200])
    hits = json.loads((mcp.tool("search", {"text": "lorem", "limit": 2}) or ["{}"])[0])
    check("search: limit", len(hits.get("hits", [])) == 2 and hits.get("total", 0) > 2, json.dumps(hits)[:300])
    gist = json.loads((mcp.tool("summarize", {"text": "x" * 5000, "focus": "the x"}) or ["{}"])[0])
    check("summarize: a small model reads, the gist comes back", gist.get("summary", "").startswith("gist ") and "the x" in open(f"{c.T}/fake.log", encoding="utf-8").read(), json.dumps(gist))
    session_gist = json.loads((mcp.tool("summarize", {"source": f"session:{sid}"}) or ["{}"])[0])
    check("     a session", session_gist.get("summary", "").startswith("gist "), json.dumps(session_gist))
    args = [line for line in open(f"{c.T}/fake.log", encoding="utf-8") if line.startswith("ARGV") and '"-p"' in line and "--input-format" not in line]
    check("     by the small model, no tool", bool(args) and '"haiku"' in args[-1] and '"--tools"' in args[-1], args[-1][:300] if args else "")
    mcp.tool("session_context", {"session": sid, "source": f"session:{sid}", "summarize": True})
    c.wait(lambda: any("(its summary)" in p for p in c.prompts()), 10)
    check("session_context summarize: the gist given", any("(its summary)" in p and "gist " in p for p in c.prompts()), str(c.prompts()[-1:])[:300])
    stats = (mcp.tool("token_stats", {}) or [""])[0]
    check("token_stats: compact by default", "# Total" in stats and "# Hot spots" in stats and "# By day" not in stats, stats[:300])
    mcp.proc.kill()
finally:
    c.clean()
fake_harness.finish()
