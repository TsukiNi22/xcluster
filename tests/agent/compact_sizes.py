#!/usr/bin/env python3
# The context a session holds at most, by its type: the old two keys still read, the other types inheriting, the order of the rules (set on the
# session > category / tag > project > model > type), bad values refused, a change applied to an open session on the same conversation, a session
# already over the new size compacted when asked there (a setting waits, /update session applies it), a size over the window of the model told
# once, promote / demote taking the size of the new type.
# Usage: tests/agent/compact_sizes.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The context at most by type of session, with its overrides."""
import json
import os

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

USAGE = json.dumps({"totalTokens": 130000, "maxTokens": 300000, "autoCompactThreshold": 270000, "categories": []})
c = Core("compact-sizes", '[ui]\nnotify = false\nmachine_days = 0\n[sessions]\ncontext = "200k"\n[commands]\nclaude = "{AGENT}"\n',
         "fake_claude.py", env={"FAKE_CONTEXT_USAGE": USAGE})

def windows(sid: str = "") -> list:  # of the agents of the sessions (of one), in start order: not the one-shot questions of xcluster
    found, asked = [], None  # None: a question, no settings file of a session
    for line in c.log().splitlines():
        if line.startswith("ARGV "):
            args = json.loads(line[5:])
            asked = os.path.basename(args[args.index("--settings") + 1]).removesuffix(".json") if "--input-format" in args else None
        elif line.startswith("WINDOW ") and asked and sid in ("", asked):
            found.append(line[7:].strip())
    return found

def idle(sid: str) -> bool:
    return c.wait(lambda: c.listed(sid).get("state") == "idle" and c.listed(sid).get("queued", 0) == 0, 30)

def started(name: str, **more: object) -> tuple:
    if "kind" not in more:
        more["parent"] = root  # the spawns of the user are annexes: a tree for its sub-sessions
    sid = c.spawn(name, "hello", **more)
    c.wait(lambda: windows(sid) != [], 20)
    idle(sid)
    return sid, (windows(sid) or [""])[-1]

def put(section: str, key: str, value: str) -> dict:
    return c.ask({"cmd": "settings_set", "section": section, "key": key, "value": value})

def restarted(before: int, size: str, sec: float = 30) -> bool:
    return c.wait(lambda: size in windows()[before:], sec)

def compacts() -> int:
    return sum("/compact" in p for p in c.prompts())

def said(sid: str, words: str) -> int:
    return sum(words in text for text in c.told(sid))

def held_by(sid: str) -> str:  # said with a failure: what keeps a change of its agent waiting - the session, what each thread of the core sleeps in
    kept = {k: c.listed(sid).get(k) for k in ("state", "step", "queued", "waiting", "background_busy", "agents", "context")}
    waits = []
    for thread in os.listdir(f"/proc/{c.core.pid}/task"):
        with open(f"/proc/{c.core.pid}/task/{thread}/wchan", encoding="utf-8") as out:
            waits.append(out.read())
    return f"{json.dumps(kept)[:900]} threads: {sorted(waits)} log: {c.log()[-600:]}"

c.start()
try:
    root = c.spawn("root", "hello", kind="global")
    idle(root)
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
    put("compaction", "by_label", "docs=140k")  # over what a session holds (130k): taken at once
    _, window = started("by-project")
    check("order: project over the model and the type", window == "175k", window)
    labelled, _ = started("by-label")
    before = len(windows())
    c.ask({"cmd": "describe", "session": labelled, "category": "docs"})
    check("       category over the project (labelled once open)", restarted(before, "140k"), str(windows()[before:]))
    given, window = started("by-spawn", context="150k")
    check("       the size given at the start over all", window == "150k", window)
    before = len(windows())
    c.ask({"cmd": "describe", "session": given, "category": "docs"})
    c.wait(lambda: False, 5)
    check("       still after a label", windows()[before:] == [], str(windows()[before:]))
    put("compaction", "by_project", "")
    put("compaction", "by_label", "")
    _, window = started("by-model", backend="claude/sonnet")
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
    compacted = c.wait(lambda: compacts() > seen, 30)
    check("over the new size: compacted", compacted, "" if compacted else str(c.prompts()[-5:]) + held_by(sub))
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
    idle(sub)

    def slash(text: str) -> dict:
        return c.ask({"cmd": "slash", "session": sub, "text": text}).get("data") or {}

    def listed() -> dict:
        data = c.ask({"cmd": "actions", "session": sub, "filter": "pick:context_size:"}).get("data") or []
        return {a.get("id"): a.get("title", "") for a in data}

    check("/autocompact alone: the list of sizes", slash("/autocompact").get("ui") == "pick:context_size:")
    ids = listed()
    check("the list: the presets and one typed", {"context_size:default", "context_size:200k", "context_size:1M", "context_size:custom"} <= set(ids), str(ids))
    before = len(windows())
    slash("/autocompact 230k")
    check("/autocompact <size>: as /context", restarted(before, "230k"), str(windows()[before:]))
    idle(sub)
    check("a custom size shown as the current choice", any("230k (custom)" in title for title in listed().values()), str(listed()))
    for text in ("/autocompact 5M", "/context 50k"):
        refused = slash(text)
        check(f"{text}: refused with the bounds", refused.get("error") is True and "100k to 1M" in refused.get("message", ""), str(refused))
    before = len(windows())
    refused = c.ask({"cmd": "action", "session": sub, "id": "context_size:custom", "input": "abc"}).get("data") or {}
    check("a typed size invalid: refused with the bounds", refused.get("error") is True and "100k to 1M" in refused.get("message", ""), str(refused))
    c.ask({"cmd": "action", "session": sub, "id": "context_size:custom", "input": "0.24M"})
    check("             a valid one applied", restarted(before, "240k"), str(windows()[before:]))
    idle(sub)

    slash("/context default")
    idle(sub)
    c.ask({"cmd": "send", "session": sub, "text": "fill"})  # its context told again: 130k held
    c.wait(lambda: any("fill" in p for p in c.prompts()), 20)
    idle(sub)
    seen = compacts()
    before = len(windows())
    put("sessions", "context", "110k")
    c.wait(lambda: False, 6)
    check("a setting under what it holds: waits, no compaction", compacts() == seen and "110k" not in windows(sub), str(windows(sub)))
    check("                              told once", said(sub, "context at most 110k waits") == 1, str(c.told(sub)))
    check("                              shown in /context", "waits:" in json.dumps(slash("/context")), str(slash("/context"))[:600])
    slash("/update session")
    check("/update session: applied, compacted", c.wait(lambda: compacts() > seen, 30) and restarted(before, "110k"), str(windows()[before:]))
    idle(sub)
    again = slash("/update session")
    check("                 nothing left: up to date", "up to date" in again.get("message", ""), str(again))

    # over [sessions] update_ask_tokens: /update sessions asks first, applied when sent again
    c.ask({"cmd": "send", "session": sub, "text": "fill again"})
    c.wait(lambda: any("fill again" in p for p in c.prompts()), 20)
    idle(sub)
    put("sessions", "update_ask_tokens", "1000")
    seen = compacts()
    put("sessions", "context", "105k")
    c.wait(lambda: said(sub, "context at most 105k waits") == 1, 20)
    first = slash("/update sessions")
    check("/update sessions over the threshold: asked first", "again within 2 min" in first.get("message", "") and compacts() == seen, str(first))
    slash("/update sessions")
    check("                 sent again: applied", c.wait(lambda: compacts() > seen, 30), str(c.prompts()[-5:]))

    put("sessions", "context", "260k")
    c.stop()
    c.start()
    _, window = started("after-restart")
    check("a custom size of the settings kept after a restart", window == "260k", window)
    put("sessions", "context", "auto")
    plain, _ = started("left")
    left = c.ask({"cmd": "slash", "session": plain, "text": "/autocompact 200k"}).get("data") or {}
    check("size at auto: /autocompact left to Claude Code", left.get("local") is False, str(left))
finally:
    c.stop()
finish()
