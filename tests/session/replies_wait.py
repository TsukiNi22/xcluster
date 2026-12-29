#!/usr/bin/env python3
# [agent] replies_wait: the answer of a turn whose background still runs, with no question, starts no turn of the global session: it goes
# with its next prompt (here the final answer of the same session).
# Usage: tests/session/replies_wait.py [path/to/xcluster]   (default: <repository>/xcluster)
"""An interim answer waits for the next prompt of its reader."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("replieswait", '[ui]\nnotify = false\nmachine_days = 0\n[agent]\nreplies_wait = true\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_wake.py",
         enabled=True)

def holding(word: str) -> list:
    return [prompt for prompt in c.prompts() if word in prompt]

try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 20)
    c.spawn("builder", "run the build", parent="g", reply=True, origin="mcp")  # as session_spawn: its answer owed to the global session
    check("the final answer reaches the global session", c.wait(lambda: bool(holding("final result after the build")), 40), c.log()[-2000:])
    waited = holding("waiting for it")
    check("the interim answer came with it, not as a turn of its own", len(waited) == 1 and "final result after the build" in waited[0], str(waited))
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
