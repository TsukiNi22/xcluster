#!/usr/bin/env python3
# The global session reminded to dispatch ([agent] delegate_reminder): hidden with each prompt of the user (never with a callback), once a
# turn at its next step when it edits a project itself, never in its transcript, off: nothing; `xcluster send` typed in its shell answers back
# like its tool session_send (CLUSTER_RUN_SESSION=g), --no-reply: not; a command of the agent (/compact) given first, nothing hidden before it.
# Usage: tests/manager/delegate_reminder.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The dispatch reminders of the global session."""
import json
import subprocess
import time
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check, BIN

AGENT = {"FAKE_WRITE": "0.5", "FAKE_TOOL": "1.5", "FAKE_STEPS": "3"}
PROMPT = "<xcluster-reminder>You are the dispatcher"
WORK = "<xcluster-reminder>You are doing the work of a project yourself"

c = Core("delegate", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_steps.py", AGENT, enabled=True)

def idle(sid: str) -> bool:
    return c.listed(sid).get("state") == "idle"

def shown(sid: str) -> str:
    """What its transcript shows as typed or told."""
    rows = [json.loads(line) for line in c.session_log(sid).splitlines() if line.strip()]
    return "\n".join(r.get("text", "") for r in rows if r.get("kind") in (0, 5))

def cli(*args: str) -> str:
    """xcluster typed in the shell of the global session."""
    env = dict(c.env, CLUSTER_RUN_SESSION="g")
    return subprocess.run([BIN, *args], env=env, capture_output=True, text=True, timeout=30).stdout

try:
    c.start()
    c.wait(lambda: idle("g"), 20)
    c.ask({"cmd": "send", "session": "g", "text": "hello plain"})
    c.wait(lambda: "hello plain" in c.log(), 15)
    at = c.log().find("hello plain")
    check("a prompt of the user: the reminder with it", PROMPT in c.log()[:at], c.log()[-800:])
    c.wait(lambda: idle("g"), 15)
    check("      hidden: not in its transcript", "xcluster-reminder" not in shown("g"), shown("g")[-600:])

    c.ask({"cmd": "send", "session": "g", "text": "[reply from w (s9)] plain answer", "origin": "mcp"})
    c.wait(lambda: "plain answer" in c.log(), 15)
    c.wait(lambda: idle("g"), 15)
    log = c.log()
    check("a callback: no reminder", log.count(PROMPT) == 1, log[-800:])

    c.ask({"cmd": "send", "session": "g", "text": "/compact"})
    c.wait(lambda: "/compact" in c.log(), 15)
    c.wait(lambda: idle("g"), 15)
    log = c.log()
    check("a command of the agent (/compact): first in its message, nothing hidden before it", "PROMPT /compact" in log and log.count(PROMPT) == 1,
          log[-800:])

    c.ask({"cmd": "send", "session": "g", "text": "please edit tool"})
    check("it edits a project itself: reminded at its next step", c.wait(lambda: "MIDTURN " + WORK in c.log(), 15), c.log()[-800:])
    c.wait(lambda: idle("g"), 20)
    check("      once a turn", c.log().count("MIDTURN " + WORK) == 1, c.log()[-800:])
    check("      hidden too", "xcluster-reminder" not in shown("g"), shown("g")[-600:])

    w1 = c.spawn("w1")
    c.wait(lambda: idle(w1), 15)
    said = cli("send", w1, "plain from the shell")
    check("xcluster send in its shell: told its answer comes back", "comes back to you" in said, said)
    check("      the answer back to it", c.wait(lambda: "[reply from w1" in c.log(), 20), c.log()[-800:])
    check("      marked from the global session", "[from the global session] plain from the shell" in c.log(), c.log()[-800:])
    c.wait(lambda: idle(w1) and idle("g"), 20)
    replies = c.log().count("[reply from w1")
    said = cli("send", w1, "plain quiet", "--no-reply")
    c.wait(lambda: "plain quiet" in c.log(), 15)
    c.wait(lambda: idle(w1), 15)
    check("      --no-reply: no answer back", "comes back" not in said and not c.wait(lambda: c.log().count("[reply from w1") > replies, 4), c.log()[-800:])

    before = c.log().count(PROMPT)
    c.ask({"cmd": "settings_set", "section": "agent", "key": "delegate_reminder", "value": "off"})
    c.wait(lambda: idle("g"), 15)
    time.sleep(1.5)  # taken by the sessions at the next second
    c.ask({"cmd": "send", "session": "g", "text": "after off plain"})
    c.wait(lambda: "after off plain" in c.log(), 15)
    log = c.log()
    check("off: no reminder", log.count(PROMPT) == before, log[-800:])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
