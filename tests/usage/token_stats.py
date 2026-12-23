#!/usr/bin/env python3
# The token statistics (token_stats: the control, the MCP tool, /tokens, xcluster tokens): each turn recorded with its origin (a prompt
# of the global session, a callback of xcluster), its context by part (get_context_usage), the tokens its tool results brought; summed
# by period (today, 7 days, 30 days, lifetime), by kind, origin, part of the context, tool (built-in, xcluster's MCP), session; the hot
# spots; rendered for a model (rtk), as Markdown, exported to files (md, pdf).
# Usage: tests/usage/token_stats.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The token statistics."""
import json
import os
import subprocess

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

CONTEXT = {"categories": [{"id": "system_prompt", "name": "System prompt", "tokens": 3000, "kind": "used"}, {"id": "skills", "name": "Skills", "tokens": 6000, "kind": "used"},
                          {"id": "messages", "name": "Messages", "tokens": 1000, "kind": "used"}, {"id": "free", "name": "Free space", "tokens": 290000, "kind": "free"}],
           "totalTokens": 10000, "maxTokens": 300000, "autoCompactThreshold": 267000}
c = Core("token-stats", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_usage.py",
         env={"FAKE_TOOL": "1", "FAKE_CONTEXT_USAGE": json.dumps(CONTEXT)})
try:
    c.start("--no-global")
    first = c.spawn("first", "hello")
    c.wait(lambda: c.listed(first).get("state") == "idle", 20)
    c.wait(lambda: (c.listed(first).get("context") or {}).get("window") == 300000, 10, 0.3)
    c.ask({"cmd": "send", "session": first, "text": "the job is done", "raw": True, "prompt_origin": "wake"})
    c.wait(lambda: c.listed(first).get("state") == "idle" and len(c.ask({"cmd": "transcript", "session": first}).get("data", {}).get("entries", [])) >= 4, 20)

    def report() -> dict:
        return c.ask({"cmd": "token_stats", "format": "json"}).get("data") or {}

    c.wait(lambda: (report().get("total") or [{}])[0].get("n") == 2, 20, 0.5)
    r = report()
    origins = {row["name"]: row["values"][0] for row in r.get("origin", [])}
    tools = {row["name"]: row["values"][0] for row in r.get("tools", [])}
    kinds = {row["name"]: row["values"][0] for row in r.get("tool_kinds", [])}
    parts = {row["name"]: row["values"][0] for row in r.get("context", [])}
    check("two turns, 3000 counted each", r.get("total", [{}])[0].get("n") == 2 and r["total"][0].get("c") == 6000, json.dumps(r.get("total"))[:300])
    check("every period", len(r.get("total", [])) == 4 and r["total"][3].get("n") == 2, json.dumps(r.get("total"))[:300])
    check("by origin: the callback of xcluster", origins.get("callbacks of xcluster", {}).get("n") == 1, json.dumps(origins)[:400])
    check("     the prompt that made it (a spawn of the control: communication)", origins.get("communication (sessions, global)", {}).get("n") == 1, json.dumps(origins)[:400])
    check("by tool: the Read results (8000 characters: 2000 tokens a turn)", tools.get("Read", {}).get("t") == 4000 and tools["Read"].get("n") == 2, json.dumps(tools)[:400])
    check("     xcluster's MCP, its own kind", kinds.get("mcp-internal (xcluster)", {}).get("t") == 200 and kinds.get("built-in", {}).get("t") == 4000, json.dumps(kinds)[:400])
    check("by part of the context: skills the biggest", parts.get("skills", {}).get("c", 0) > parts.get("system prompt", {}).get("c", 0) > 0, json.dumps(parts)[:400])
    check("by kind: the cache read and the output", any(row["name"].startswith("cache read") for row in r.get("kind", [])), json.dumps(r.get("kind"))[:300])
    check("the heaviest turns", len(r.get("heaviest", [])) == 2, json.dumps(r.get("heaviest"))[:300])
    check("the hot spots (the context read again: 1/3 of the counted)", any("cache read" in spot.get("what", "") for spot in r.get("hot", [])), json.dumps(r.get("hot"))[:500])
    ledger = open(f"{c.T}/data/usage.jsonl", encoding="utf-8").read().splitlines()
    last = json.loads(ledger[-1])
    check("the ledger keeps the attribution", last.get("origin") == "wake" and last.get("tools", {}).get("Read") == 2000 and last.get("ctx", {}).get("skills") == 6000, ledger[-1][:300])

    compact = c.ask({"cmd": "token_stats"}).get("data", "")
    check("rtk by default: compact lines", isinstance(compact, str) and "# Total" in compact and "|" in compact and "# Hot spots" in compact, str(compact)[:400])
    some = c.ask({"cmd": "token_stats", "sections": "origin"}).get("data", "")
    check("     only the sections asked", "# By origin" in some and "# Total" not in some, some[:300])
    md = c.ask({"cmd": "token_stats", "export": "md", "path": f"{c.T}/stats.md"}).get("data", {}).get("path", "")
    text = open(md, encoding="utf-8").read() if md and os.path.exists(md) else ""
    check("the Markdown export", "## By origin of the turn" in text and "| --- |" in text, text[:300])
    pdf = c.ask({"cmd": "token_stats", "export": "pdf", "path": f"{c.T}/stats.pdf"}, timeout=90)
    made = pdf.get("data", {}).get("path", "")
    check("the PDF export (or why not)", (made and os.path.getsize(made) > 1000) or "no way to make a PDF" in pdf.get("error", ""), json.dumps(pdf)[:300])
    shown = json.dumps(c.ask({"cmd": "slash", "session": first, "text": "/tokens"}))
    check("/tokens: a popup", "By origin" in shown and "Hot spots" in shown, shown[:400])
    cli = subprocess.run([fake_harness.BIN, "--rtk", "tokens", "rtk", "total,tools"], env=c.env, capture_output=True, text=True, timeout=30)
    check("xcluster tokens: the same report", "# Total" in cli.stdout and "# Tools" in cli.stdout and "Read" in cli.stdout, (cli.stdout + cli.stderr)[:400])
    blocks = c.ask({"cmd": "stats"})
    stats = c.ask({"cmd": "status", "session": blocks.get("data", {}).get("id", "")})
    check("the Stats session: its token blocks", "stats-tk-origin" in json.dumps(stats) and "stats-tk-hot" in json.dumps(stats), json.dumps(stats)[:300])
finally:
    c.clean()
fake_harness.finish()
