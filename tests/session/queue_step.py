#!/usr/bin/env python3
# A prompt queued while a turn runs (one alone: the same in every mode but end, [sessions] queue_given): like the queue of Claude Code, kept here (editable) while the
# agent only writes, given to claude as soon as one of its tools runs and taken at its next step (the same turn, never a turn of its own);
# queued during a turn without a tool: sent at its end, as the next turn.
# Usage: tests/session/queue_step.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The queued prompts given at the next step."""
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("queue-step", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_steps.py", {"FAKE_WRITE": "2.5", "FAKE_TOOL": "4"})
try:
    c.start("--no-global")
    sid = c.spawn("steps", "use a tool")
    c.wait(lambda: c.listed(sid).get("state") == "working", 15, 0.1)
    c.ask({"cmd": "send", "session": sid, "text": "EARLY-PROMPT"})
    time.sleep(1.5)
    check("the agent only writes: kept here, editable", c.listed(sid).get("queued") == 1 and "EARLY-PROMPT" not in c.log(), str(c.listed(sid))[:200])
    check("its tool runs: given to it", c.wait(lambda: "MIDTURN EARLY-PROMPT" in c.log(), 6, 0.1), c.log())
    check("     shown as given (no longer taken back)", c.wait(lambda: c.listed(sid).get("queue_given") == 1, 3, 0.1), str(c.listed(sid).get("queue_given")))
    c.wait(lambda: c.listed(sid).get("state") == "idle", 15)
    check("taken in the same turn", "saw: EARLY-PROMPT" in c.session_log(sid), c.session_log(sid)[-400:])
    check("     the turn over: out of the queue", c.listed(sid).get("queued") == 0, str(c.listed(sid).get("queued")))
    check("     never sent again as a turn of its own", c.prompts().count("EARLY-PROMPT") == 0, str(c.prompts()))
    check("     in the transcript once", c.session_log(sid).count("EARLY-PROMPT") == 2, c.session_log(sid)[-400:])  # the prompt, the answer saying it

    c.ask({"cmd": "send", "session": sid, "text": "plain writing"})
    c.wait(lambda: c.listed(sid).get("state") == "working", 15, 0.1)
    c.ask({"cmd": "send", "session": sid, "text": "LATE-PROMPT"})
    check("a turn without a tool: sent at its end, as the next turn", c.wait(lambda: "LATE-PROMPT" in c.prompts(), 12, 0.1), c.log())
    check("     never given in the middle", "MIDTURN LATE-PROMPT" not in c.log(), c.log())
    check("the core alive", c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
