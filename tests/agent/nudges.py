#!/usr/bin/env python3
# The nudges of a turn ([agent] list_reminder, code_nudge): 15 tool calls with no task list, or the 3rd call of xcluster's tools one by one,
# each reminded once a turn at the next step, hidden (never in its transcript); off: nothing.
# Usage: tests/agent/nudges.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The task list and code mode nudges."""
import json
import time
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

AGENT = {"FAKE_WRITE": "0.2", "FAKE_TOOL": "0.3", "FAKE_STEPS": "18"}
LIST = "MIDTURN <xcluster-reminder>15 tool calls this turn and no task list"
CODE = "MIDTURN <xcluster-reminder>3 xcluster tool calls one by one this turn"

c = Core("nudges", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_steps.py", AGENT)

def idle(sid: str) -> bool:
    return c.listed(sid).get("state") == "idle"

def shown(sid: str) -> str:
    """What its transcript shows as typed or told."""
    rows = [json.loads(line) for line in c.session_log(sid).splitlines() if line.strip()]
    return "\n".join(r.get("text", "") for r in rows if r.get("kind") in (0, 5))

def turn(sid: str, text: str) -> None:
    steps = c.log().count("STEP 18")
    c.ask({"cmd": "send", "session": sid, "text": text})
    c.wait(lambda: c.log().count("STEP 18") > steps, 30)
    c.wait(lambda: idle(sid), 15)

try:
    c.start()
    w1 = c.spawn("w1")
    w2 = c.spawn("w2")
    c.wait(lambda: idle(w1) and idle(w2), 20)

    turn(w1, "run tool")
    check("18 commands, no task list: reminded once at its next step", c.log().count(LIST) == 1, c.log()[-800:])
    check("      the 3rd command is no xcluster call: no code mode nudge", CODE not in c.log(), c.log()[-800:])
    check("      hidden: not in its transcript", "xcluster-reminder" not in shown(w1), shown(w1)[-600:])

    turn(w2, "run xctool")
    check("xcluster's tools one by one: code mode reminded once", c.log().count(CODE) == 1, c.log()[-800:])
    check("      its 15 calls with no list: that reminder too", c.log().count(LIST) == 2, c.log()[-800:])

    turn(w1, "again tool")
    check("each turn counted again: reminded in the next turn too", c.log().count(LIST) == 3, c.log()[-800:])

    c.ask({"cmd": "settings_set", "section": "agent", "key": "list_reminder", "value": "false"})
    c.ask({"cmd": "settings_set", "section": "agent", "key": "code_nudge", "value": "false"})
    time.sleep(1.5)  # taken by the sessions at the next second
    turn(w1, "off tool")
    turn(w2, "off xctool")
    check("off: no task list reminder", c.log().count(LIST) == 3, c.log()[-800:])
    check("off: no code mode nudge", c.log().count(CODE) == 1, c.log()[-800:])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
