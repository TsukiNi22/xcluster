#!/usr/bin/env python3
# The view preferences shared by the sessions of a kind (3.1.0): a state.json written before (a view per session) migrated - each kind
# gets the view of its session used last -, a panel shown or hidden on one session reaches every session of its kind and no other kind,
# the pinned item folded the same, a new session of a kind takes its view, everything kept over a restart.
# Usage: tests/ui/kind_views.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The view preferences of each kind of session."""
import json
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

CONFIG = '[ui]\nnotify = false\nmachine_days = 0\nrestore = "always"\n[commands]\nclaude = "{AGENT}"\n[sessions]\nsession_policy = "parent-child"\n'
c = Core("kind-views", CONFIG, "fake_claude.py", enabled=True)
work = f"{c.T}/work"

def old(sid: str, kind: str, panels: list, used: int) -> dict:
    """A session as a version before 3.1.0 wrote it: its own panels."""
    return {"id": sid, "name": sid, "cwd": work, "backend": "claude", "created": 1, "kind": kind, "parent": "g" if kind == "sub-session" else "",
            "panels": panels, "used_at": used}

state = {"version": 1, "next": 10, "sessions": [old("s1", "sub-session", ["git"], 10), old("s2", "sub-session", ["cost", "diff"], 20),
                                                old("s3", "annex", ["files"], 5), old("s4", "annex", ["skills"], 30)]}
with open(f"{c.T}/data/state.json", "w", encoding="utf-8") as out:
    json.dump(state, out)

def view(sid: str) -> tuple:
    s = c.listed(sid)
    return (sorted(s.get("panels") or []), bool(s.get("pin_folded")))

def saved_views() -> dict:
    return json.load(open(f"{c.T}/data/state.json", encoding="utf-8")).get("views") or {}

try:
    c.start()
    c.wait(lambda: all(c.listed(s) != {} for s in ("g", "s1", "s2", "s3", "s4")), 20)
    g = view("g")
    check("migration: the sub-sessions take the view of the one used last", view("s1") == (["cost", "diff"], False) and view("s2") == (["cost", "diff"], False),
          f"{view('s1')} {view('s2')}")
    check("           the annexes theirs", view("s3") == (["skills"], False) and view("s4") == (["skills"], False), f"{view('s3')} {view('s4')}")
    c.ask({"cmd": "rename", "session": "s1", "name": "s1"})   # a save
    c.wait(lambda: "sub-session" in saved_views(), 10)
    check("           written to state.json (views)", saved_views().get("sub-session", {}).get("panels") == ["cost", "diff"]
          and saved_views().get("annex", {}).get("panels") == ["skills"], str(saved_views()))

    # a panel shown on one sub-session: every sub-session, no other kind
    c.ask({"cmd": "ui_panel", "session": "s1", "panel": "git"})
    c.wait(lambda: "git" in view("s2")[0], 5)
    check("panel: shown on s1, s1 and s2 show it", "git" in view("s1")[0] and "git" in view("s2")[0], f"{view('s1')} {view('s2')}")
    check("       the annexes and the global untouched", "git" not in view("s3")[0] and "git" not in view("s4")[0] and view("g") == g,
          f"{view('s3')} {view('s4')} {view('g')} {g}")
    c.ask({"cmd": "ui_panel", "session": "s2", "panel": "cost"})
    c.wait(lambda: "cost" not in view("s1")[0], 5)
    check("       hidden on s2: hidden on s1 too", view("s1")[0] == ["diff", "git"], str(view("s1")))

    # the pinned item folded on an annex: every annex
    c.ask({"cmd": "ui_pin_fold", "session": "s3", "folded": True})
    c.wait(lambda: view("s4")[1], 5)
    check("pin fold: folded on s3, s4 folded too", view("s3")[1] and view("s4")[1], f"{view('s3')} {view('s4')}")
    check("          the sub-sessions and the global not", not view("s1")[1] and not view("s2")[1] and not view("g")[1], f"{view('s1')} {view('g')}")

    # a new session: the view of its kind
    a = c.spawn("from-ui")
    check("new: an annex made in an interface, the annexes' view", c.listed(a).get("kind") == "annex" and view(a) == (["skills"], True), f"{c.listed(a).get('kind')} {view(a)}")
    sub = (c.ask({"cmd": "spawn", "cwd": work, "name": "by-global", "origin": "mcp"}).get("data") or {}).get("id", "")
    check("     a sub-session of the global, the sub-sessions' view", c.listed(sub).get("kind") == "sub-session" and view(sub) == (["diff", "git"], False),
          f"{c.listed(sub).get('kind')} {view(sub)}")

    # a restart: kept
    c.stop()
    c.start()
    c.wait(lambda: c.listed("s4") != {} and c.listed("s2") != {}, 20)
    check("restart: the views kept", view("s2") == (["diff", "git"], False) and view("s4") == (["skills"], True), f"{view('s2')} {view('s4')}")
finally:
    c.stop()
    c.clean()
fake_harness.finish()
