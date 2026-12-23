#!/usr/bin/env python3
# Keep warm: the cache life is a choice (5 / 60 / auto) shown with keep warm: hidden from the settings while it is off (set refused), listed
# with its choices once it is on, set to 60 then auto; an old free number of minutes read as the nearest of 5 / 60.
# Usage: tests/usage/keep_warm_ttl.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The cache life of keep warm: a choice shown with keep warm."""
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

BASE = '[ui]\nnotify = false\nmachine_days = 0\n[sessions]\nkeep_warm = "{mode}"\n{more}[commands]\nclaude = "{{AGENT}}"\n'

def row(c: Core) -> dict | None:
    for s in c.ask({"cmd": "settings_get", "section": "sessions"}).get("data") or []:
        if s.get("key") == "keep_warm_ttl":
            return s
    return None

def until(c: Core, value: str | None, seconds: float = 8) -> bool:
    end = time.time() + seconds
    while time.time() < end:
        got = row(c)
        if (got.get("value") if got else None) == value:
            return True
        time.sleep(0.3)
    return False

c = Core("warm-ttl", BASE.format(mode="off", more=""), "fake_claude_mon.py")
try:
    c.start("--no-global")
    check("keep warm off: the cache life not in the settings", row(c) is None, str(row(c)))
    got = c.ask({"cmd": "settings_set", "section": "sessions", "key": "keep_warm_ttl", "value": "60"})
    check("... and not set", got.get("ok") is False and "keep warm is off" in got.get("error", ""), str(got)[:200])
    c.ask({"cmd": "settings_set", "section": "sessions", "key": "keep_warm", "value": "chosen"})
    check("keep warm on: shown, 5 by default", until(c, "5"), str(row(c)))
    check("... its choices: 5 / 60 / auto", (row(c) or {}).get("choices") == ["5", "60", "auto"], str(row(c)))
    got = c.ask({"cmd": "settings_set", "section": "sessions", "key": "keep_warm_ttl", "value": "60"})
    check("set to 60", got.get("ok") is True and until(c, "60"), str(got)[:200] + str(row(c)))
    got = c.ask({"cmd": "settings_set", "section": "sessions", "key": "keep_warm_ttl", "value": "45"})
    check("a number out of the choices: refused", got.get("ok") is False, str(got)[:200])
    c.ask({"cmd": "settings_set", "section": "sessions", "key": "keep_warm_ttl", "value": "auto"})
    check("auto", until(c, "auto"), str(row(c)))
finally:
    c.stop()
    c.clean()

for old, want in (("45", "60"), ("10", "5")):
    c = Core("warm-ttl-old", BASE.format(mode="all", more=f"keep_warm_ttl = {old}\n"), "fake_claude_mon.py")
    try:
        c.start("--no-global")
        check(f"an old keep_warm_ttl = {old}: read as {want}", until(c, want), str(row(c)))
    finally:
        c.stop()
        c.clean()
fake_harness.finish()
