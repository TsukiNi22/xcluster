#!/usr/bin/env python3
# The vision view (3.5.0): every project at a glance from the code only (no model, 0 token) - a common timeline (one row per project) and a
# card per project; the sessions of one git repository (its sub-folders too) are one project; the Ctrl+K entry and the local /vision (never sent
# to the agent) open it.
# Usage: tests/vision.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Every project at a glance."""
import json
import os

import fake_harness
from fake_harness import Core, check

c = Core("vision", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", enabled=True)

try:
    os.makedirs(f"{c.T}/work/alpha/.git", exist_ok=True)
    os.makedirs(f"{c.T}/work/alpha/src", exist_ok=True)
    os.makedirs(f"{c.T}/work/beta", exist_ok=True)
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 20)
    a1 = c.spawn("a-root", cwd=f"{c.T}/work/alpha")
    a2 = c.spawn("a-src", cwd=f"{c.T}/work/alpha/src")
    b1 = c.spawn("b-one", cwd=f"{c.T}/work/beta")
    c.wait(lambda: all(c.listed(s).get("state") == "idle" for s in (a1, a2, b1)), 20)
    got = c.ask({"cmd": "action", "id": "vision", "session": "g"}).get("data") or {}
    text = got.get("message", "")
    check("the Ctrl+K entry: its own view", got.get("ui") == "vision" and "Timeline" in text, json.dumps(got)[:400])
    check("     a card per project, one git repository = one project", text.count("┌ alpha") == 1 and text.count("┌ beta") == 1, text)
    check("     its sessions on its card (two in alpha)", any(line.startswith("│ sessions ●●") for line in text.splitlines()), text)
    check("     a row per project on the timeline", sum(1 for line in text.splitlines() if line.startswith(("alpha", "beta"))) == 2, text)
    before = len(c.prompts())
    got = c.ask({"cmd": "slash", "session": "g", "text": "/vision"}).get("data") or {}
    check("/vision: local, the same view", got.get("local") is True and got.get("ui") == "vision" and "┌ beta" in got.get("message", ""), json.dumps(got)[:300])
    check("     never sent to the agent", not any("/vision" in p for p in c.prompts()[before:]), str(c.prompts()[before:]))
finally:
    c.clean()
fake_harness.finish()
