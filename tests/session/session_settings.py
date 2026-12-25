#!/usr/bin/env python3
# The settings file of a session (claude --settings <runtime>/settings/<id>.json): the poll hook (xcluster-run --hook post), a sub-session's
# claude.ai connectors (none: all taken away; some given: the others denied; changed later: written again), the lean profile (the skills of
# other kinds of projects by their name only), the global session left with its own; [agent] poll_hint / lean_profile off: not given.
# Usage: tests/session/session_settings.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The settings file given to each session."""
import json
import os
import time
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

AGENT = {"FAKE_CLAUDE_SKILLS": "luau-strict-typing,roblox-dev:setup,cpp-style,python-style,docs-update",
         "FAKE_CLAUDE_MCP": "claude.ai Gmail,claude.ai Canva,xcluster"}

c = Core("settingsfile", '[ui]\nnotify = false\nmachine_days = 0\n[agent]\nrtk_hook = false\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", AGENT,
         enabled=True)

def idle(sid: str) -> bool:
    return c.listed(sid).get("state") == "idle"

def settings_of(sid: str, after: int = 0) -> dict:
    """The settings file of its latest start (after the <after>-th one), {} when none was given."""
    starts = [json.loads(line[5:]) for line in c.log().splitlines() if line.startswith("ARGV ")]
    mine = [argv for argv in starts if any(a.endswith(f"/settings/{sid}.json") for a in argv)][after:]
    if not mine:
        return {}
    path = mine[-1][mine[-1].index("--settings") + 1]
    with open(path, encoding="utf-8") as out:
        return json.load(out)

def spawn_given(name: str, connectors: list) -> str:
    """A session spawned with the claude.ai connectors it may use."""
    return (c.ask({"cmd": "spawn", "cwd": f"{c.T}/work/plain", "name": name, "parent": "g", "connectors": connectors}).get("data") or {}).get("id", "")

def starts_of(sid: str) -> int:
    return sum(f"/settings/{sid}.json" in line for line in c.log().splitlines() if line.startswith("ARGV "))

try:
    os.makedirs(f"{c.T}/work/cpp", exist_ok=True)
    os.makedirs(f"{c.T}/work/plain", exist_ok=True)   # no project file in it or under it
    with open(f"{c.T}/work/cpp/CMakeLists.txt", "w", encoding="utf-8") as out:
        out.write("project(x)\n")
    c.start()
    c.wait(lambda: idle("g"), 20)
    w1 = c.spawn("w1", cwd=f"{c.T}/work/cpp", parent="g")   # a sub-session of the global one (made in an interface: an annex, left whole)
    w2 = spawn_given("w2", ["Gmail"])
    c.wait(lambda: idle(w1) and idle(w2) and bool(settings_of(w1)) and bool(settings_of(w2)), 20)

    s1 = settings_of(w1)
    hook = ((s1.get("hooks") or {}).get("PostToolUse") or [{}])[0]
    check("the poll hook: PostToolUse on Bash", hook.get("matcher") == "Bash" and hook["hooks"][0]["command"].endswith("xcluster-run --hook post"), json.dumps(s1))
    check("a sub-session given no connector: all taken away", s1.get("disableClaudeAiConnectors") is True, json.dumps(s1))
    lean = s1.get("skillOverrides") or {}
    check("lean profile, a C++ project: Roblox and Python skills by their name only",
          lean == {"luau-strict-typing": "name-only", "roblox-dev:setup": "name-only", "python-style": "name-only"}, json.dumps(lean))

    s2 = settings_of(w2)
    check("Gmail given: the other connectors denied", s2.get("permissions", {}).get("deny") == ["mcp__claude_ai_Canva"] and "disableClaudeAiConnectors" not in s2, json.dumps(s2))
    check("      not a C++ project: its C++ skills by name too", (s2.get("skillOverrides") or {}).get("cpp-style") == "name-only", json.dumps(s2))
    argv2 = [json.loads(line[5:]) for line in c.log().splitlines() if line.startswith("ARGV ") and f"/settings/{w2}.json" in line][-1:]
    taken = argv2[0][argv2[0].index("--disallowedTools") + 1:] if argv2 and "--disallowedTools" in argv2[0] else []
    check("lean_deny: a sub-session never gets ListAgents, SendFeedback, Artifact, ScheduleWakeup", all(t in taken for t in ("ListAgents", "SendFeedback", "Artifact", "ScheduleWakeup")),
          json.dumps(argv2))

    sg = settings_of("g")
    check("the global session: its hook and xcluster allowed only (connectors and skills its own)",
          sorted(sg) == ["hooks", "permissions"] and sg["permissions"] == {"allow": ["mcp__xcluster"], "deny": []}, json.dumps(sg))
    check("sub_bash_max: a sub-session reads 8000 characters of a command output", s1.get("bashOutputMaxChars") == 8000 and "bashOutputMaxChars" not in sg, json.dumps(s1))
    check("sub_short_skills off: the skill list of claude", "skillListingBudgetFraction" not in s1, json.dumps(s1))

    before = starts_of(w1)
    said = c.ask({"cmd": "connectors", "session": w1, "connectors": ["Canva"]})
    check("connectors changed: restarted on the same conversation", c.wait(lambda: starts_of(w1) > before, 20), json.dumps(said))
    s1 = settings_of(w1)
    check("      written again: Gmail denied now", s1.get("permissions", {}).get("deny") == ["mcp__claude_ai_Gmail"], json.dumps(s1))

    c.ask({"cmd": "settings_set", "section": "agent", "key": "poll_hint", "value": "false"})
    c.ask({"cmd": "settings_set", "section": "agent", "key": "lean_profile", "value": "false"})
    c.ask({"cmd": "settings_set", "section": "agent", "key": "sub_bash_max", "value": "0"})
    c.ask({"cmd": "settings_set", "section": "agent", "key": "task_tools", "value": "global"})
    time.sleep(1.5)
    spawned = c.ask({"cmd": "spawn", "cwd": f"{c.T}/work/plain", "name": "w3", "parent": "g", "connectors": ["*"]})
    w3 = (spawned.get("data") or {}).get("id", "")
    c.wait(lambda: idle(w3) and starts_of(w3) > 0, 20)
    s3 = settings_of(w3)
    check("all connectors, hook and lean off: xcluster's tools allowed only", s3 == {"permissions": {"allow": ["mcp__xcluster"], "ask": ["mcp__xcluster__heavy_run", "mcp__xcluster__jobs_add"], "deny": []}},
          json.dumps({"settings": s3, "spawn": spawned, "listed": c.listed(w3) if w3 else {}}))
    argv3 = [json.loads(line[5:]) for line in c.log().splitlines() if line.startswith("ARGV ") and f"/settings/{w3}.json" in line][-1:]
    check("task_tools global: a sub-session started without the task tools", bool(argv3) and "TaskCreate" in argv3[0] and "TodoWrite" in argv3[0], json.dumps(argv3))
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
