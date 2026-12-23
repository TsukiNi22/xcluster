#!/usr/bin/env python3
# The vision view (3.5.0): every project at a glance from the code only (no model, 0 token) - a common timeline (one row per project) and a
# card per project; the sessions of one git repository (its sub-folders too) are one project; the Ctrl+K entry and the local /vision (never sent
# to the agent) open it.
# Usage: tests/agent/vision.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Every project at a glance."""
import json
import os

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("vision", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", enabled=True)

try:
    os.makedirs(f"{c.T}/work/alpha/.git", exist_ok=True)
    os.makedirs(f"{c.T}/work/alpha/src", exist_ok=True)
    os.makedirs(f"{c.T}/work/beta", exist_ok=True)
    with open(f"{c.T}/work/alpha/src/shot.png", "wb") as f:  # the last picture of alpha: its thumbnail (made after its sessions start: touched below)
        f.write(b"\x89PNG\r\n\x1a\n" + b"\0" * 32)
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 20)
    a1 = c.spawn("a-root", cwd=f"{c.T}/work/alpha")
    a2 = c.spawn("a-src", cwd=f"{c.T}/work/alpha/src")
    b1 = c.spawn("b-one", cwd=f"{c.T}/work/beta")
    c.wait(lambda: all(c.listed(s).get("state") == "idle" for s in (a1, a2, b1)), 20)
    os.utime(f"{c.T}/work/alpha/src/shot.png")
    got = c.ask({"cmd": "action", "id": "vision", "session": "g"}).get("data") or {}
    text = got.get("message", "")
    check("the Ctrl+K entry: its own view", got.get("ui") == "vision" and "Timeline" in text, json.dumps(got)[:400])
    # idle with no step: one line each in the idle group
    check("     one entry per project, one git repository = one project", text.count("○ alpha") == 1 and text.count("○ beta") == 1 and "IDLE (2)" in text, text)
    check("     its sessions on its line (two in alpha)", any("○ alpha" in line and "a-root" in line and "a-src" in line for line in text.splitlines()), text)
    check("     the counts first", text.startswith("2 projects · 3 sessions"), text)
    check("     a row per project on the timeline", sum(1 for line in text.splitlines() if line.startswith(("alpha", "beta"))) == 2, text)
    drawn = got.get("data") or {}
    projects = {p.get("name"): p for p in drawn.get("projects", [])}
    check("the window and the web page: the timeline drawn (svg, a row per project)", drawn.get("svg", "").startswith("<svg") and ">alpha" in drawn.get("svg", "")
          and ">beta" in drawn.get("svg", ""), str(drawn.get("svg", ""))[:300])
    check("     the last picture of a project: its thumbnail", projects.get("alpha", {}).get("image", "").endswith("shot.png")
          and not projects.get("beta", {}).get("image"), json.dumps(projects)[:400])
    check("     its gist asked as the view opens (a placeholder meanwhile)", all(p.get("gist_pending") or p.get("gist") for p in projects.values())
          and ("summary coming" in text or all(p.get("gist") for p in projects.values())), json.dumps(projects)[:400])
    before = len(c.prompts())
    got = c.ask({"cmd": "slash", "session": "g", "text": "/vision"}).get("data") or {}
    check("/vision: local, the same view", got.get("local") is True and got.get("ui") == "vision" and "○ beta" in got.get("message", ""), json.dumps(got)[:300])
    check("     never sent to the agent", not any("/vision" in p for p in c.prompts()[before:]), str(c.prompts()[before:]))
finally:
    c.clean()
fake_harness.finish()
