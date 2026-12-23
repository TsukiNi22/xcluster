#!/usr/bin/env python3
# A costly /compact (3.5.0): typed in an interface, it asks first in a popup (Cancel first, then Compact now with its cost in tokens) instead of
# the old hold (send it again within 2 min); Cancel sends nothing, Compact now sends the /compact typed (its arguments kept) at once.
# Usage: tests/ui/compact_popup.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The Cancel / Compact popup of a costly /compact."""
import json

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

# a claude whose turn tells its context (5777 tokens, the cache warm after it: a /compact ~12x a prompt now), its prompts logged
c = Core("compact", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_stream.py",
         {"FAKE_CHUNKS": "1", "FAKE_EVERY": "0", "FAKE_PAUSE": "0"}, enabled=True)

def compacts() -> list:
    return [p for p in c.prompts() if "/compact" in p]

try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 15)
    c.ask({"cmd": "send", "session": "g", "text": "hello"})
    c.wait(lambda: (c.listed("g").get("context") or {}).get("used", 0) > 0 and c.listed("g").get("state") == "idle", 20)
    got = c.ask({"cmd": "slash", "session": "g", "text": "/compact keep the plan", "ui": True}).get("data") or {}
    check("a costly /compact asks first (its popup, its cost in tokens)", got.get("local") is True and str(got.get("ui", "")).startswith("pick:compact:")
          and "tokens" in got.get("message", ""), json.dumps(got)[:300])
    check("... nothing sent yet", not compacts(), str(c.prompts()))
    sid = str(got.get("ui", "")).split(":", 2)[-1]
    options = [a.get("id") for a in (c.ask({"cmd": "actions", "session": "g", "filter": f"pick:compact:{sid}"}).get("data") or [])]
    check("its options: Cancel first, then Compact now", options[:2] == ["cancel", f"compact_go:{sid}"], str(options))
    got = c.ask({"cmd": "action", "id": f"compact_go:{sid}", "session": "g"})
    check("Compact now: the /compact typed sent at once, its arguments kept", c.wait(lambda: any("keep the plan" in p for p in compacts()), 10),
          json.dumps(got)[:300] + " " + str(c.prompts()))
finally:
    c.clean()
fake_harness.finish()
