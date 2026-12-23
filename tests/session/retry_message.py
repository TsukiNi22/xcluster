#!/usr/bin/env python3
# A turn whose answer ended by itself is never an error, whatever the agent's result says of it (nothing to retry, "continue" asked anyway:
# "Go on." only); a failed one is retried with its reason.
# Usage: tests/session/retry_message.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The retry / continue prompts, and no false error."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("retry-message", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py")
try:
    c.start()
    sid = c.spawn("work", "flagged end")
    c.wait(lambda: c.listed(sid).get("state") == "idle" and "all done" in c.session_log(sid), 30)
    check("an ended turn flagged by the agent: nothing to retry", c.listed(sid).get("resumable") == "", str(c.listed(sid).get("resumable")))
    check("     no error in its transcript", '"error_during' not in c.session_log(sid) and c.session_log(sid).count("all done") == 1, c.session_log(sid)[-1500:])
    c.ask({"cmd": "resume", "session": sid})
    check("     continued anyway: go on, no reason", c.wait(lambda: any("[continue] Go on." in p for p in c.prompts()), 20), c.log()[-1500:])
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20)
    c.ask({"cmd": "send", "session": sid, "text": "apidown"})
    check("a failed turn: to retry", c.wait(lambda: c.listed(sid).get("resumable") == "failed", 30), str(c.listed(sid)))
    done = c.ask({"cmd": "resume", "session": sid}).get("data")
    check("     retried", "retried" in str(done), str(done))
    check("     with its reason", c.wait(lambda: any("[retry] Last turn failed: API Error: 529 Overloaded" in p for p in c.prompts()), 20), c.log()[-1500:])
finally:
    c.stop()
    c.clean()
fake_harness.finish()
