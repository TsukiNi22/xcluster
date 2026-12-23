#!/usr/bin/env python3
# A prompt given to claude while its turn runs and taken by it (at a step: its transcript names its id) leaves the queue at once: a quit or an
# update stopping that turn never sends it again. One given and not taken yet (the core stopped while the tool runs) is sent again after it.
# Usage: tests/session/queue_taken.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The prompts given during a turn and taken by claude never sent twice."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("queue-taken", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_steps.py",
         {"FAKE_WRITE": "1.5", "FAKE_TOOL": "4", "FAKE_LONG": "60"})
try:
    c.start("--no-global", "--restore")
    sid = c.spawn("steps", "use a tool, long")
    c.wait(lambda: c.listed(sid).get("state") == "working", 15, 0.1)
    c.ask({"cmd": "send", "session": sid, "text": "TAKEN-PROMPT"})
    check("given to claude while its tool runs", c.wait(lambda: "MIDTURN TAKEN-PROMPT" in c.log(), 8, 0.1), c.log()[-400:])
    check("     taken at its next step: out of the queue, the turn still running",
          c.wait(lambda: c.listed(sid).get("queued") == 0, 10, 0.2) and c.listed(sid).get("state") == "working", {k: v for k, v in c.listed(sid).items() if k in ("queued", "queue_given", "state")})
    c.stop()
    c.start("--no-global", "--restore")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20)
    c.wait(lambda: "TAKEN-PROMPT" in c.prompts(), 6, 0.2)
    check("a restart: the prompt it took never sent again", "TAKEN-PROMPT" not in c.prompts(), str(c.prompts()))

    c.ask({"cmd": "send", "session": sid, "text": "use a tool again, long"})
    c.wait(lambda: c.listed(sid).get("state") == "working", 15, 0.1)
    c.ask({"cmd": "send", "session": sid, "text": "KEPT-PROMPT"})
    check("given while its tool runs", c.wait(lambda: "MIDTURN KEPT-PROMPT" in c.log(), 8, 0.1), c.log()[-400:])
    c.stop()  # before its next step: claude never took it
    c.start("--no-global", "--restore")
    check("a restart before it took it: sent again", c.wait(lambda: "KEPT-PROMPT" in c.prompts(), 25, 0.2), str(c.prompts()))
    check("     once", c.prompts().count("KEPT-PROMPT") == 1, str(c.prompts()))
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
