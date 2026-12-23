#!/usr/bin/env python3
# The sensitive wipe (palette: Wipe everything, control: wipe): every session and the trash deleted for good, what they said gone from the
# files of xcluster and from the conversations Claude Code kept of them, nothing else touched (another conversation of Claude Code, a file a
# link points to); refused to an agent.
# Usage: tests/ui/wipe.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The sensitive wipe."""
import json
import os

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("wipe", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", {"FAKE_CLAUDE_TRANSCRIPT": "1"})

def holding(root: str, needle: bytes) -> list:
    # the files under root that hold needle
    found = []
    for folder, _, files in os.walk(root):
        for name in files:
            path = os.path.join(folder, name)
            if os.path.islink(path):
                continue
            try:
                with open(path, "rb") as file:
                    if needle in file.read():
                        found.append(path)
            except OSError:
                pass
    return found

try:
    c.start("--no-global")
    first = c.spawn("first", "SECRET-ONE")
    second = c.spawn("second", "SECRET-TWO")
    c.wait(lambda: c.listed(first).get("state") == "idle" and c.listed(second).get("state") == "idle", 20)
    c.ask({"cmd": "close", "session": second})
    data, claude = f"{c.T}/data", f"{c.T}/home/.claude"
    os.makedirs(f"{data}/pictures", exist_ok=True)
    with open(f"{data}/pictures/s1-1.png", "w", encoding="utf-8") as out:
        out.write("SECRET-PICTURE")
    with open(f"{data}/history.jsonl", "a", encoding="utf-8") as out:
        out.write(json.dumps({"text": "SECRET-HISTORY"}) + "\n")
    with open(f"{c.T}/outside.txt", "w", encoding="utf-8") as out:
        out.write("SECRET-OUTSIDE")
    os.symlink(f"{c.T}/outside.txt", f"{data}/pictures/link.png")
    with open(f"{claude}/projects/fake/other-conversation.jsonl", "w", encoding="utf-8") as out:
        out.write("SECRET-KEEP\n")
    os.makedirs(f"{claude}/file-history/00000000-0000-0000-0000-000000000001", exist_ok=True)
    with open(f"{claude}/file-history/00000000-0000-0000-0000-000000000001/v1", "w", encoding="utf-8") as out:
        out.write("SECRET-FILE-HISTORY")
    check("what they said is on the disk", len(holding(data, b"SECRET-ONE")) > 0 and len(holding(claude, b"SECRET-")) > 1, str(holding(c.T, b"SECRET-")))

    refused = c.ask({"cmd": "wipe", "origin": "mcp"})
    check("an agent cannot wipe", refused.get("ok") is False, json.dumps(refused)[:200])
    check("     nothing changed", c.listed(first).get("id") == first)
    done = c.ask({"cmd": "wipe"}, 60)
    check("the user wipes", done.get("ok") is True and (done.get("data") or {}).get("sessions") == 2, json.dumps(done)[:300])
    check("     files overwritten with zeros", (done.get("data") or {}).get("files", 0) >= 4 and (done.get("data") or {}).get("bytes", 0) > 0, json.dumps(done)[:300])
    check("no session left", [s for s in c.ask({"cmd": "list"}).get("data") or [] if not s.get("global")] == [], json.dumps(c.ask({"cmd": "list"}))[:300])
    check("the trash empty", not (c.ask({"cmd": "trash"}).get("data") or []), json.dumps(c.ask({"cmd": "trash"}))[:300])
    left = [p for p in holding(data, b"SECRET-") + holding(claude, b"SECRET-") if not p.endswith("other-conversation.jsonl")]
    check("nothing said left in xcluster's files nor Claude Code's", left == [], str(left))
    check("another conversation of Claude Code kept", holding(claude, b"SECRET-KEEP") != [], str(holding(claude, b"SECRET-")))
    with open(f"{c.T}/outside.txt", encoding="utf-8") as kept:
        check("a file a link pointed to: untouched", kept.read() == "SECRET-OUTSIDE")
    check("the core alive", c.core.poll() is None)
    again = c.spawn("again", "hello")
    check("     and working: a new session", c.wait(lambda: c.listed(again).get("state") == "idle", 20), str(c.listed(again))[:200])
finally:
    c.clean()

# ---- with the global session: a new conversation for it, its log emptied (still written), its memory gone
g = Core("wipe-global", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", {"FAKE_CLAUDE_TRANSCRIPT": "1"}, enabled=True)
try:
    g.start()
    g.ask({"cmd": "send", "session": "g", "text": "SECRET-GLOBAL"})
    check("global: what it was told is on the disk", g.wait(lambda: "SECRET-GLOBAL" in g.session_log("g") and g.listed("g").get("state") == "idle", 20),
          g.session_log("g")[-300:])
    slug = "".join(ch if ch.isalnum() else "-" for ch in f"{g.T}/data/global")
    memory = f"{g.T}/home/.claude/projects/{slug}/memory"
    os.makedirs(memory, exist_ok=True)
    with open(f"{memory}/MEMORY.md", "w", encoding="utf-8") as out:
        out.write("SECRET-MEMORY")
    done = g.ask({"cmd": "wipe"}, 60)
    check("global: wiped", done.get("ok") is True, json.dumps(done)[:300])
    check("     nothing it said left", holding(f"{g.T}/data", b"SECRET-") + holding(f"{g.T}/home", b"SECRET-") == [], str(holding(g.T, b"SECRET-")))
    check("     its memory gone", not os.path.exists(f"{memory}/MEMORY.md"))
    g.ask({"cmd": "send", "session": "g", "text": "after the wipe"})
    check("     it goes on (its log written again)", g.wait(lambda: "after the wipe" in g.session_log("g"), 20), g.session_log("g")[-300:])
finally:
    g.clean()
fake_harness.finish()
