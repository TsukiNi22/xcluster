#!/usr/bin/env python3
# Run while asleep (3.5.0): off by default, turned on only by hand - the Ctrl+K entry or the local /awake (never sent to the agent, 0 token) -
# its popup says it, the palette and the page show it while on; /awake off (or the entry again) turns it off.
# Usage: tests/desktop/stay_awake.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The run-while-asleep switch."""
import json

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("awake", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", enabled=True)

def titles() -> list:
    return [a.get("title", "") for a in (c.ask({"cmd": "actions", "session": "g"}).get("data") or []) if a.get("id") == "awake"]

def is_on() -> bool:
    found = titles()
    return bool(found) and "ON" in found[0]

try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 15)
    check("off by default", bool(titles()) and not is_on(), str(titles()))
    got = c.ask({"cmd": "action", "id": "awake", "session": "g"}).get("data") or {}
    check("the Ctrl+K entry turns it on, its popup says it", "ON" in got.get("message", "") and got.get("ui") == "message", json.dumps(got)[:300])
    check("the palette shows it on", is_on(), str(titles()))
    before = len(c.prompts())
    got = c.ask({"cmd": "send", "session": "g", "text": "/awake off"})
    check("/awake off: done locally", got.get("ok") is True and c.wait(lambda: not is_on(), 10), json.dumps(got)[:300])
    check("... never sent to the agent", not any("/awake" in p for p in c.prompts()[before:]), str(c.prompts()[before:]))
finally:
    c.clean()
fake_harness.finish()
