#!/usr/bin/env python3
# A tool call which cannot work as made says why and what was meant (near names, synonyms, the arguments of the tool), a
# refusal says who can change it, and the tools of a sub-session never vanish because xcluster was not there for a moment.
# Usage: tests/agent/tool_help.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Unknown tools, bad arguments, refusals, the tool list with no core."""
import json
import subprocess

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("toolhelp", '[ui]\nnotify = false\nmachine_days = 0\n[agent]\nrtk_hook = false\nsub_schedules = true\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py")

def mcp(method: str, params: dict, env: dict) -> dict:
    line = json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params}) + "\n"
    out = subprocess.run([fake_harness.BIN, "mcp"], env=env, input=line, capture_output=True, text=True, timeout=60, cwd=c.T)
    answers = [json.loads(x) for x in out.stdout.splitlines() if x.strip()]
    return next((a.get("result", {}) for a in answers if a.get("id") == 1), {})

def call(name: str, arguments: dict, session: str = "") -> tuple:
    env = dict(c.env, XCLUSTER_SESSION=session) if session else c.env
    result = mcp("tools/call", {"name": name, "arguments": arguments}, env)
    return "\n".join(block.get("text", "") for block in result.get("content", [])), result.get("isError", False)

try:
    c.start("--no-global")
    worker = c.spawn("worker", "hello")
    c.wait(lambda: c.listed(worker).get("state") == "idle", 20)

    text, error = call("cron_create", {"prompt": "x"})
    check("an unknown tool: nothing done, the near ones with their arguments", error and "unknown tool cron_create" in text and "schedule_add(" in text and "when" in text, text[:400])
    text, error = call("session_create", {})
    check("     a synonym found (create: spawn)", error and "session_spawn(" in text, text[:400])
    text, error = call("zzzz_qqq", {})
    check("     nothing near: said, no random name", error and "No near name" in text, text[:300])
    text, error = call("mcp__xcluster__session_list", {})
    check("a full name is taken", not error and "worker" in text, text[:300])
    text, error = call("schedule_add", {"at": "+5m", "prompt": "x"})
    check("bad arguments: the error, the arguments of the tool, the one meant", error and "arguments of schedule_add(" in text and "did you mean when?" in text, text[:600])

    text, error = call("session_spawn", {}, worker)
    check("a sub-session refused: why, and that no setting opens it", error and "is off for the sub-sessions" in text and "global session" in text, text[:400])
    check("     no arguments told for a refusal", "arguments of" not in text, text[:400])
    text, error = call("cron_create", {}, worker)
    check("     an unknown tool: only its own suggested", error and "schedule_add(" in text and "session_spawn(" not in text, text[:400])

    gone = dict(c.env, XCLUSTER_SESSION=worker, XCLUSTER_SOCKET=f"{c.T}/nothing-there")
    names = [tool.get("name") for tool in mcp("tools/list", {}, gone).get("tools", [])]
    check("xcluster not reached: a sub-session keeps tools listed, never none", "schedule_add" in names and "report_status" in names, str(names))
finally:
    c.clean()
fake_harness.finish()
