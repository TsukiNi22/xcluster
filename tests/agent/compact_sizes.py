#!/usr/bin/env python3
# The context a session holds at most, by its type: the old two keys still read, the other types inheriting, the order of the rules (set on the
# session > category / tag > project > model > type), bad values refused, a change applied to an open session on the same conversation, a session
# already over the new size compacted, a size over the window of the model told once, promote / demote taking the size of the new type.
# Usage: tests/agent/compact_sizes.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The context at most by type of session, with its overrides."""
import json

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

USAGE = json.dumps({"totalTokens": 130000, "maxTokens": 300000, "autoCompactThreshold": 270000, "categories": []})
c = Core("compact-sizes", '[ui]\nnotify = false\nmachine_days = 0\n[sessions]\ncontext = "200k"\n[commands]\nclaude = "{AGENT}"\n',
         "fake_claude.py", env={"FAKE_CONTEXT_USAGE": USAGE})

def windows() -> list:
    return [line[7:].strip() for line in c.log().splitlines() if line.startswith("WINDOW ")]

def idle(sid: str) -> bool:
    return c.wait(lambda: c.listed(sid).get("state") == "idle" and c.listed(sid).get("queued", 0) == 0, 30)

def started(name: str, **more: object) -> tuple:
    before = len(windows())
    sid = c.spawn(name, "hello", **more)
    c.wait(lambda: len(windows()) > before, 20)
    idle(sid)
    return sid, windows()[-1]

def put(section: str, key: str, value: str) -> dict:
    return c.ask({"cmd": "settings_set", "section": section, "key": key, "value": value})

def restarted(before: int, size: str, sec: float = 30) -> bool:
    return c.wait(lambda: size in windows()[before:], sec)

def compacts() -> int:
    return sum("/compact" in p for p in c.prompts())

def said(sid: str, words: str) -> int:
    return sum(words in text for text in c.told(sid))

c.start()
try:
    sub, window = started("plain")
    check("old keys: a sub-session takes [sessions] context", window == "200k", window)
    annex, window = started("outside", kind="annex")
    check("          an annex inherits it (nothing set)", window == "200k", window)

    check("bad: a size under 100k refused", not put("compaction", "one_shot", "50k").get("ok", False))
    check("     same as an unknown type refused", not put("compaction", "global", "same as nothing").get("ok", False))
    check("     same as on the root refused", not put("global", "context", "same as sub-session").get("ok", False))
    check("     an override without a size refused", not put("compaction", "by_label", "docs").get("ok", False))

    before = len(windows())
    put("sessions", "context", "180k")
    check("a changed size applied to an open session", restarted(before, "180k"), str(windows()[before:]))
    idle(sub)
    idle(annex)
    check("under its size: no compaction", compacts() == 0, str(c.prompts()))

    put("compaction", "by_model", "sonnet=300k")
    put("compaction", "by_project", "work=175k")
    put("compaction", "by_label", "docs=120k")
    _, window = started("by-project")
    check("order: project over the model and the type", window == "175k", window)
    labelled, _ = started("by-label")
    before = len(windows())
    c.ask({"cmd": "describe", "session": labelled, "category": "docs"})
    check("       category over the project (labelled once open)", restarted(before, "120k"), str(windows()[before:]))
    given, window = started("by-spawn", context="150k")
    check("       the size given at the start over all", window == "150k", window)
    before = len(windows())
    c.ask({"cmd": "describe", "session": given, "category": "docs"})
    c.wait(lambda: False, 5)
    check("       still after a label", windows()[before:] == [], str(windows()[before:]))
    put("compaction", "by_project", "")
    put("compaction", "by_label", "")
    _, window = started("by-model")
    check("       model over the type", window == "300k", window)
    put("compaction", "by_model", "")

    put("global", "context", "500k")
    put("compaction", "annex", "same as root")
    _, window = started("outside2", kind="annex")
    check("inheritance: same as root", window == "500k", window)
    put("compaction", "one_shot", "100k")
    _, window = started("once", one_shot=True)
    check("             a one-shot takes its own", window == "100k", window)

    idle(sub)
    before = len(windows())
    answer = c.ask({"cmd": "set_context", "session": sub, "value": "275k"})
    told = str((answer.get("data") or {}).get("message", ""))
    check("set on the session: its reason told", "275k, from: this session" in told, str(answer))
    check("                    applied, same conversation", restarted(before, "275k"), str(windows()[before:]))
    idle(sub)
    before = len(windows())
    c.ask({"cmd": "slash", "session": sub, "text": "/context default"})
    check("/context default: back to the settings", restarted(before, "180k"), str(windows()[before:]))
    idle(sub)

    c.ask({"cmd": "send", "session": sub, "text": "more"})  # a turn of its agent of now: its context told (130k)
    c.wait(lambda: any("more" in p for p in c.prompts()), 20)
    idle(sub)
    seen = compacts()
    c.ask({"cmd": "set_context", "session": sub, "value": "120k"})
    check("over the new size: compacted", c.wait(lambda: compacts() > seen, 30), str(c.prompts()[-5:]))
    idle(sub)

    before = len(windows())
    c.ask({"cmd": "set_context", "session": sub, "value": "750k"})
    restarted(before, "750k")
    idle(sub)
    c.ask({"cmd": "send", "session": sub, "text": "again"})  # its context report: the window of its model
    check("over the window of the model: told", c.wait(lambda: said(sub, "over the window") > 0, 30), str(c.told(sub)))
    c.wait(lambda: False, 5)
    check("                              once", said(sub, "over the window") == 1, str(c.told(sub)))
    c.ask({"cmd": "set_context", "session": sub, "value": "default"})
    idle(sub)

    put("compaction", "sub_global", "400k")
    c.wait(lambda: False, 4)
    idle(sub)
    before = len(windows())
    done = c.ask({"cmd": "promote", "session": sub})
    check("promote: the size of its new type", restarted(before, "400k"), str(done) + str(windows()[before:]))
    idle(sub)
    before = len(windows())
    done = c.ask({"cmd": "demote", "session": sub})
    check("demote: back to the size of a sub-session", restarted(before, "180k"), str(done) + str(windows()[before:]))
finally:
    c.stop()
finish()
