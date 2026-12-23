#!/usr/bin/env python3
# The context of a session by part (like /context of Claude Code): asked to claude after its start and after each turn with the control
# request get_context_usage (nothing written in the conversation, no turn), its window and auto-compact threshold taken from it, shown in
# status; a claude that refuses the request (older) is never asked again.
# Usage: tests/usage/context_parts.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The context of a session by part."""
import json
import subprocess
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

USAGE = {"categories": [{"id": "system_prompt", "name": "System prompt", "tokens": 2720, "kind": "used"},
                        {"id": "system_tools", "name": "System tools", "tokens": 1021, "kind": "used"},
                        {"id": "skills", "name": "Skills", "tokens": 9960, "kind": "used"},
                        {"id": "messages", "name": "Messages", "tokens": 1352, "kind": "used"},
                        {"id": "system_tools_deferred", "name": "System tools (deferred)", "tokens": 18566, "kind": "deferred"},
                        {"id": "autocompact_buffer", "name": "Autocompact buffer", "tokens": 33000, "kind": "buffer"},
                        {"id": "free_space", "name": "Free space", "tokens": 252000, "kind": "free"}],
         "totalTokens": 15053, "maxTokens": 300000, "rawMaxTokens": 300000, "autoCompactThreshold": 267000, "isAutoCompactEnabled": True,
         "messageBreakdown": {"toolCallTokens": 10, "toolResultTokens": 20, "attachmentTokens": 30, "assistantMessageTokens": 40, "userMessageTokens": 50}}
CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n'

c = Core("context-parts", CONFIG, "fake_claude.py", {"FAKE_CONTEXT_USAGE": json.dumps(USAGE)})
try:
    c.start("--no-global")
    sid = c.spawn("parts", "hello")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 15)
    c.wait(lambda: "parts" in c.ask({"cmd": "status", "session": sid}).get("data", {}).get("context", {}), 10)
    context = c.ask({"cmd": "status", "session": sid}).get("data", {}).get("context", {})
    parts = context.get("parts", {})
    check("asked to claude, told in status", parts.get("skills", {}).get("tokens") == 9960 and parts.get("system_prompt", {}).get("name") == "System prompt", json.dumps(context)[:400])
    check("     the window of claude (its settings), not 200k", context.get("window") == 300000, json.dumps(context)[:200])
    check("     the auto-compact threshold", context.get("auto_compact_at") == 267000, json.dumps(context)[:200])
    check("     the deferred / buffer parts apart", parts.get("system_tools_deferred", {}).get("kind") == "deferred" and parts.get("autocompact_buffer", {}).get("kind") == "buffer", json.dumps(parts)[:300])
    check("     the messages by kind", context.get("messages", {}).get("tool results") == 20, json.dumps(context.get("messages"))[:200])
    check("never a prompt nor a turn", len(c.prompts()) == 1 and all("get_context_usage" not in p for p in c.prompts()), str(c.prompts())[:300])
    asked = c.log().count("CONTEXT_ASKED")
    time.sleep(3.2)
    c.ask({"cmd": "send", "session": sid, "text": "again"})
    check("asked again after a turn", c.wait(lambda: c.log().count("CONTEXT_ASKED") > asked, 10), str(c.log().count("CONTEXT_ASKED")))
    # the window draws the parts too (offscreen): it keeps running
    window = subprocess.Popen([fake_harness.BIN, "--gui"], env=dict(c.env, QT_QPA_PLATFORM="offscreen"), stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    time.sleep(4)
    out = window.stderr.read1(4096).decode("utf-8", "replace") if window.poll() is not None and window.stderr else ""
    if window.poll() is not None and ("built without" in out or "display" in out.lower()):
        print("ok   no window here: not run", flush=True)
    else:
        check("the window draws them (offscreen)", window.poll() is None, out[:300])
    window.kill()
    window.wait()
finally:
    c.clean()

c = Core("context-parts-old", CONFIG, "fake_claude.py")
try:
    c.start("--no-global")
    sid = c.spawn("old", "hello")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 15)
    time.sleep(3.2)
    c.ask({"cmd": "send", "session": sid, "text": "again"})
    c.wait(lambda: sum("again" in p for p in c.prompts()) == 1 and c.listed(sid).get("state") == "idle", 15)
    time.sleep(1)
    status = c.ask({"cmd": "status", "session": sid}).get("data", {})
    check("a claude without it: asked once, never again", c.log().count("CONTEXT_ASKED") == 1, str(c.log().count("CONTEXT_ASKED")))
    check("     no error shown, the plain gauge kept", "parts" not in status.get("context", {}) and "Unsupported" not in c.session_log(sid), json.dumps(status.get("context"))[:200])
finally:
    c.clean()
fake_harness.finish()
