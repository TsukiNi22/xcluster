#!/usr/bin/env python3
# The usage by scope (/usage, the control usage, the MCP): a session, this run of xcluster, the windows of the account, today, 7 days,
# lifetime - its tokens, the ones the limits count (cache read x0.1, output x5), its cost, its share of each window (its counted tokens
# among every use of the window on this computer, the transcripts of Claude Code included, times what the account used of it); xcluster over
# every instance of this computer (their own ledgers, stopped ones too) and a second table by instance; this instance (every run of it) between
# this run and every instance, the scopes inside each other (their shares never shrink), each named in /usage (the session, since when).
# Usage: tests/usage/usage_scopes.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The usage by scope."""
import datetime
import json
import os

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("usage-scopes", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_usage.py")
try:
    # a session of Claude Code outside xcluster: 3000 in, 600 out (6000 counted) in the windows
    outside = f"{c.T}/home/.claude/projects/outside"
    os.makedirs(outside)
    stamp = datetime.datetime.now(datetime.timezone.utc).isoformat().replace("+00:00", "Z")
    with open(f"{outside}/other.jsonl", "w", encoding="utf-8") as out:
        out.write(json.dumps({"type": "assistant", "timestamp": stamp, "requestId": "req_out", "message": {"id": "msg_out", "role": "assistant", "model": "claude-sonnet-5-5",
                              "content": [], "usage": {"input_tokens": 3000, "output_tokens": 600}}}) + "\n")
    # an independent instance (stopped): its own ledger, 1000 in, 200 out (2000 counted)
    os.makedirs(f"{c.T}/data/instances/side")
    with open(f"{c.T}/data/instances/side/usage.jsonl", "w", encoding="utf-8") as out:
        out.write(json.dumps({"time": int(datetime.datetime.now().timestamp()) - 60, "vendor": "anthropic", "model": "claude-sonnet-5-5", "session": "s-side",
                              "tokens": 1200, "cache": 0, "cost": 0.1, "cost_known": True, "input": 1000, "output": 200}) + "\n")
    c.start("--no-global")
    first = c.spawn("first", "hello")
    second = c.spawn("second", "hello")
    c.wait(lambda: c.listed(first).get("state") == "idle" and c.listed(second).get("state") == "idle", 20)

    def rows() -> dict:
        data = c.ask({"cmd": "usage", "vendor": "anthropic", "session": first}).get("data") or [{}]
        return {r.get("scope"): r for r in data[0].get("scopes", {}).get("rows", [])}

    c.wait(lambda: rows().get("5h window", {}).get("counted") == 12000, 20, 0.5)
    by = rows()
    mine = by.get("this session", {})
    run = by.get("this run of xcluster", {})
    check("every scope", all(name in by for name in ("this session", "this run of xcluster", "5h window", "7d window", "today", "7 days", "lifetime")), str(list(by)))
    check("the tokens of the session (the cache read apart)", mine.get("tokens") == 1200 and mine.get("all_tokens") == 11200, json.dumps(mine)[:300])
    check("     the ones the limits count", mine.get("counted") == 3000, json.dumps(mine)[:300])
    check("     its cost", abs((mine.get("cost_usd") or 0) - 0.5) < 1e-9, json.dumps(mine)[:300])
    check("the window: every use of this computer (outside xcluster too)", by.get("5h window", {}).get("counted") == 12000, json.dumps(by.get("5h window"))[:300])
    check("     what the account used of it", by.get("5h window", {}).get("window_percent", {}).get("5h") == 40.0, json.dumps(by.get("5h window"))[:300])
    check("the share of the session: 5 h", mine.get("window_percent", {}).get("5h") == 10.0, json.dumps(mine.get("window_percent")))
    check("     7 d", mine.get("window_percent", {}).get("7d") == 2.5, json.dumps(mine.get("window_percent")))
    check("the share of this run: both sessions", run.get("counted") == 6000 and run.get("window_percent", {}).get("5h") == 20.0, json.dumps(run)[:300])
    every = next((r for name, r in by.items() if name.startswith("xcluster, every instance")), {})
    check("xcluster over every instance: this one and the other", every.get("scope") == "xcluster, every instance (2)" and every.get("counted") == 8000, json.dumps(every)[:300])
    own = by.get("this instance (main)", {})
    check("this instance: every run of it, between this run and every instance", own.get("counted") == 6000 and own.get("instance") == "main"
          and list(by).index("this run of xcluster") < list(by).index("this instance (main)") < list(by).index(every.get("scope", "")), str(list(by)))
    percent = [r.get("window_percent", {}).get("5h", 0) for r in (mine, run, own, every)]
    check("     the scopes inside each other: their shares never shrink", percent == sorted(percent) and percent[-1] <= 40.0, str(percent))
    data = c.ask({"cmd": "usage", "vendor": "anthropic", "session": first}).get("data") or [{}]
    instances = {i.get("instance"): i for i in data[0].get("scopes", {}).get("instances", [])}
    check("by instance: this one marked, its ledger", instances.get("main", {}).get("this") is True and instances.get("main", {}).get("counted") == 6000, json.dumps(instances)[:400])
    side = instances.get("side", {})
    check("     the other one (stopped): its own ledger", side.get("this") is False and side.get("counted") == 2000 and side.get("today") == 1200
          and abs((side.get("cost_usd") or 0) - 0.1) < 1e-9, json.dumps(side)[:300])
    check("     its share of the window", side.get("window_percent", {}).get("5h") == 6.7, json.dumps(side.get("window_percent")))
    shown = c.ask({"cmd": "slash", "session": first, "text": "/usage"})
    text = json.dumps(shown, ensure_ascii=False)
    check("/usage shows the table", "this session" in text and "counted" in text and "~10.0%" in text, text[:600])
    check("     what each scope is: the session by its name, the run since when, this instance", "this session (first)" in text
          and "this run of xcluster (since " in text and "this instance (main)" in text and "inside each other" in text, text[:1500])
    check("     xcluster over every instance, then a table by instance", "every instance (2)" in text and "By instance" in text and "● main" in text
          and "| side |" in text, text[:1500])
finally:
    c.clean()
fake_harness.finish()
