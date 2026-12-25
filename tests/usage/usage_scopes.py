#!/usr/bin/env python3
# The usage by scope (/usage, the control usage, the MCP): a session, this run of xcluster, the windows of the account, today, 7 days,
# lifetime - its tokens, the ones the limits count (cache read x0.1, output x5), its cost, its share of each window (no reading of the
# account kept yet: by its counted tokens among every use of the window, marked ~); every part from the transcripts of Claude Code; a
# second table by spender whose parts add up to the totals: each instance, closed sessions, Claude Code outside xcluster.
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
    stamp = datetime.datetime.now(datetime.timezone.utc).isoformat().replace("+00:00", "Z")

    def transcript(project: str, conversation: str) -> None:  # one answer: 1000 in, 200 out (2000 counted)
        os.makedirs(f"{c.T}/home/.claude/projects/{project}", exist_ok=True)
        with open(f"{c.T}/home/.claude/projects/{project}/{conversation}.jsonl", "w", encoding="utf-8") as out:
            out.write(json.dumps({"type": "assistant", "timestamp": stamp, "requestId": f"req_{conversation}", "message": {"id": f"msg_{conversation}",
                      "role": "assistant", "model": "claude-test-1", "content": [], "usage": {"input_tokens": 1000, "output_tokens": 200}}}) + "\n")

    transcript("outside", "other")       # Claude Code outside xcluster
    transcript("side", "side-conv")      # an open session of an independent instance (stopped)
    transcript("side", "gone-conv")      # a closed one of it
    os.makedirs(f"{c.T}/data/instances/side")
    with open(f"{c.T}/data/instances/side/state.json", "w", encoding="utf-8") as out:
        out.write(json.dumps({"sessions": [{"id": "s-side", "claude_id": "side-conv"}], "trash": [{"id": "s-gone", "claude_id": "gone-conv"}]}))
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
    check("xcluster over every instance: this one and the other", every.get("scope") == "xcluster, every instance (2)" and every.get("counted") == 10000, json.dumps(every)[:300])
    own = by.get("this instance (main)", {})
    check("this instance: every run of it, between this run and every instance", own.get("counted") == 6000 and own.get("instance") == "main"
          and list(by).index("this run of xcluster") < list(by).index("this instance (main)") < list(by).index(every.get("scope", "")), str(list(by)))
    percent = [r.get("window_percent", {}).get("5h", 0) for r in (mine, run, own, every)]
    check("     the scopes inside each other: their shares never shrink", percent == sorted(percent) and percent[-1] <= 40.0, str(percent))
    data = c.ask({"cmd": "usage", "vendor": "anthropic", "session": first}).get("data") or [{}]
    instances = {i.get("instance"): i for i in data[0].get("scopes", {}).get("instances", [])}
    check("by instance: this one marked", instances.get("main", {}).get("this") is True and instances.get("main", {}).get("counted") == 6000, json.dumps(instances)[:400])
    side = instances.get("side", {})
    check("     the other one (stopped): its open session", side.get("this") is False and side.get("counted") == 2000 and side.get("today") == 1200, json.dumps(side)[:300])
    check("     its share of the window", side.get("window_percent", {}).get("5h") == 7.0, json.dumps(side.get("window_percent")))
    closed = instances.get("closed and archived sessions", {})
    out = instances.get("Claude Code outside xcluster", {})
    check("     closed sessions and Claude Code outside xcluster apart, with their tokens", closed.get("counted") == 2000 and out.get("counted") == 2000, json.dumps(instances)[:600])
    check("     the parts add up to the total: tokens of today", sum(i.get("today", 0) for i in instances.values()) == by.get("today", {}).get("tokens"),
          json.dumps([by.get("today"), instances])[:600])
    check("     and the share of the window", round(sum(i.get("window_percent", {}).get("5h", 0) for i in instances.values()), 4) == 40.0, json.dumps(instances)[:600])
    shown = c.ask({"cmd": "slash", "session": first, "text": "/usage"})
    text = json.dumps(shown, ensure_ascii=False)
    check("/usage shows the table", "this session" in text and "counted" in text and "~10%" in text, text[:600])
    check("     what each scope is: the session by its name, the run since when, this instance", "this session (first)" in text
          and "this run of xcluster (since " in text and "this instance (main)" in text and "inside each other" in text, text[:1500])
    check("     xcluster over every instance, then a table by instance", "every instance (2)" in text and "By instance" in text and "● main" in text
          and "| side |" in text, text[:1500])
finally:
    c.clean()
fake_harness.finish()
