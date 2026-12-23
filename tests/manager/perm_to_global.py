#!/usr/bin/env python3
# A permission of a session which never asks the user is told to the global session with the whole command, not its description only.
# Usage: tests/manager/perm_to_global.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The permission told to the global session."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("perm-to-global", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_ask.py", enabled=True)
try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 20)
    c.spawn("work", "perm me", mode="dontAsk")

    def told() -> str:
        return "".join(line for line in c.log().splitlines() if line.startswith("PROMPT") and "[permission request" in line)

    check("told to the global with its command", c.wait(lambda: "command: rm -rf build" in told(), 30), c.log()[-2000:])
finally:
    c.stop()
    c.clean()
fake_harness.finish()
