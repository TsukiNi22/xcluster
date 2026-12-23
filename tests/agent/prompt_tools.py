#!/usr/bin/env python3
# What the system prompts promise exists: every `snake_case` name of templates/global.md, routing.md, rendering.md (the global
# session), sessions.md (the sub-sessions, every sub_* setting on) and lead.md (a sub-global) is a tool of that session, an argument
# or a value of one of its tools, a key of the settings or a field of an answer (models_policy); a tool of another kind of session
# named in a prompt is a promise it cannot keep.
# Usage: tests/agent/prompt_tools.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The tools, arguments and settings the system prompts name all exist for the session that reads them."""
import json
import os
import re
import subprocess
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

TEMPLATES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "templates")
NAME = re.compile(r"`([a-z][a-z0-9]*(?:_[a-z0-9]+)+)`")
WORD = re.compile(r"[a-z][a-z0-9]*(?:_[a-z0-9]+)+")
# an argument every tool takes (Mcp.cpp sized_); the tool of the code mode, when it is on; a field of models_policy once a model has turns
GENERIC = {"answer_tokens", "search_tools", "avg_turn_usd", "run_in_background"}  # run_in_background: a parameter of the Bash tool of Claude Code
c = Core("prompt-tools", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n[agent]\nsub_read = true\nsub_tasks = true\n'
         'sub_schedules = true\nsub_pin = true\nsub_spawn = true\nquestions = "xcluster"\n[orchestrator]\nenabled = true\nsub_add = true\n'
         'profile = "low"\nproc_dir = "{T}/proc"\n[policy]\ncross_review = "on_demand"\n[images]\nenabled = true\n', "fake_claude.py", enabled=True)

def names(*files: str) -> set:
    found = set()
    for name in files:
        with open(os.path.join(TEMPLATES, name), encoding="utf-8") as text:
            found |= set(NAME.findall(text.read()))
    return found

def words(value: object) -> set:
    # the property names, enum values and snake_case words of the descriptions of tool schemas (or the keys of an answer)
    found = set()
    if isinstance(value, dict):
        for key, inner in value.items():
            found.add(key)
            if key == "description" and isinstance(inner, str):
                found |= set(WORD.findall(inner))
            found |= words(inner)
    elif isinstance(value, list):
        for inner in value:
            found |= {inner} if isinstance(inner, str) else words(inner)
    return found

def tool_list(session: str = "") -> list:
    env = dict(c.env, XCLUSTER_SESSION=session) if session else c.env
    out = subprocess.run([fake_harness.BIN, "mcp"], env=env, input=json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/list"}) + "\n",
                         capture_output=True, text=True, timeout=30, cwd=c.T)
    return json.loads(out.stdout.splitlines()[0]).get("result", {}).get("tools", []) if out.stdout else []

try:
    c.start()
    worker = c.spawn("worker")
    c.ask({"cmd": "describe", "session": worker, "category": "work"})
    c.ask({"cmd": "settings_set", "section": "global", "key": "leads", "value": "auto"})
    c.wait(lambda: c.ask({"cmd": "lead_spawn", "category": "work"}).get("ok", False), 10)
    lead = next((s.get("id") for s in c.ask({"cmd": "list"}).get("data") or [] if s.get("lead") == "work"), "")
    full = tool_list()
    every_tool = {t["name"] for t in full} | {"report_status", "lead_push"}
    settings = c.ask({"cmd": "settings_get"}).get("data") or []
    known = words(full) | GENERIC | {s.get("key", "") for s in settings} | {v for s in settings for v in s.get("choices") or []}  # a key or a value of a setting
    known |= words(c.ask({"cmd": "models_policy"}).get("data") or {})  # routing.md: the fields of its answer
    readers = {"the global session": (names("global.md", "routing.md", "rendering.md"), {t["name"] for t in full} | GENERIC),
               "a sub-session": (names("sessions.md"), {t["name"] for t in tool_list(worker)}),
               "a sub-global": (names("lead.md"), {t["name"] for t in tool_list(lead)})}
    check("a sub-global to read lead.md", bool(lead))
    for reader, (named, own) in readers.items():
        foreign = sorted(n for n in named if n in every_tool and n not in own)
        check(f"{reader}: every tool its prompt names is its own", not foreign, f"named but not its tools: {foreign}")
        unknown = sorted(n for n in named if n not in every_tool and n not in known)
        check(f"{reader}: every other name is an argument, a value or a setting", not unknown, f"unknown: {unknown}")
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
