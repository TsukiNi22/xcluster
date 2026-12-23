#!/usr/bin/env python3
# The rotation of the tools hidden by the auto mode of the tool manager (3.5.0): per tool, counted from when it was hidden; one hidden with no
# call comes back on trial after [tools] back_unused_days, one hidden with a few calls after back_rare_days; a trial lasts period_days, then
# the tool is judged on the calls of its trial only (used: kept, else hidden again and counted anew). The dates are faked in the state files.
# Usage: tests/agent/tool_rotation.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The hidden tools back on trial."""
import json
import os
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

DAY = 86400
TOOLS = ["mcp__demo_srv__alpha_tool", "mcp__demo_srv__beta_call", "mcp__demo_srv__gamma_x"]
AGENT = {"FAKE_CLAUDE_TOOLS": "Bash,Read," + ",".join(TOOLS), "FAKE_CLAUDE_SKILLS": "", "FAKE_CLAUDE_MCP": "demo_srv"}
CONFIG = ('[ui]\nnotify = false\nmachine_days = 0\n[agent]\nrtk_hook = false\npoll_hint = false\n[commands]\nclaude = "{AGENT}"\n'
          '[tools]\nmode = "auto"\nperiod_days = 30\nhide_below = 3\nmin_history_days = 0\nback_unused_days = 7\nback_rare_days = 14\n')

c = Core("toolrot", CONFIG, "fake_claude.py", AGENT, enabled=True)
now = int(time.time())

def line(t: int, **more: str) -> str:
    return json.dumps({"t": t, **more}, separators=(",", ":")) + "\n"

def rotation() -> dict:
    with open(f"{c.T}/data/tools-rotation.json", encoding="utf-8") as f:
        return json.load(f).get("items", {})

def write_rotation(items: dict) -> None:
    with open(f"{c.T}/data/tools-rotation.json", "w", encoding="utf-8") as f:
        json.dump({"items": items}, f)

def denied() -> list:
    found = [json.loads(x[6:]) for x in c.log().splitlines() if x.startswith("FLAGS ")]
    return sorted(found[-1].get("permissions", {}).get("deny", [])) if found else ["<no overlay yet>"]

try:
    os.makedirs(f"{c.T}/data", exist_ok=True)
    with open(f"{c.T}/data/tools-catalog.json", "w", encoding="utf-8") as f:
        json.dump({"mcp": {name: [now - 40 * DAY, now - DAY] for name in TOOLS}, "skill": {}}, f)
    with open(f"{c.T}/data/stats.jsonl", "w", encoding="utf-8") as f:
        f.write(line(now - 40 * DAY, kind="start"))
        f.write(line(now - 20 * DAY, kind="tool", tool=TOOLS[1]))  # beta: one call (rare)
    # alpha hidden unused 8 days ago (back after 7: on trial now); beta hidden rare 10 days ago (back after 14: still hidden);
    # gamma on trial since 31 days (over: judged on its trial, no call -> hidden again, counted from now)
    write_rotation({TOOLS[0]: {"hidden": now - 8 * DAY, "reason": "unused"}, TOOLS[1]: {"hidden": now - 10 * DAY, "reason": "rare"},
                    TOOLS[2]: {"hidden": now - 40 * DAY, "reason": "unused", "trial": now - 31 * DAY}})
    c.start()
    check("hidden: beta (rare, 10 d of 14) and gamma (its trial over, unused); alpha back on trial",
          c.wait(lambda: denied() == [TOOLS[1], TOOLS[2]], 30), str(denied()))
    items = rotation()
    check("alpha: its trial started now", abs(items.get(TOOLS[0], {}).get("trial", 0) - now) < 120, json.dumps(items)[:300])
    check("gamma: hidden again from now, no trial", abs(items.get(TOOLS[2], {}).get("hidden", 0) - now) < 120 and "trial" not in items.get(TOOLS[2], {}),
          json.dumps(items)[:300])
    check("beta: its hidden date kept", items.get(TOOLS[1], {}).get("hidden") == now - 10 * DAY, json.dumps(items)[:300])

    # alpha's trial over with 3 calls during it: kept (no longer in the rotation); beta now 15 d hidden: on trial
    with open(f"{c.T}/data/stats.jsonl", "a", encoding="utf-8") as f:
        for i in range(3):
            f.write(line(now - (5 - i) * DAY, kind="tool", tool=TOOLS[0]))
    items[TOOLS[0]]["trial"] = now - 31 * DAY
    items[TOOLS[1]]["hidden"] = now - 15 * DAY
    write_rotation(items)
    check("alpha used during its trial: kept; beta back on trial; gamma still hidden", c.wait(lambda: denied() == [TOOLS[2]], 90, 1), str(denied()))
    items = rotation()
    check("alpha out of the rotation", TOOLS[0] not in items, json.dumps(items)[:300])
    check("beta on trial", items.get(TOOLS[1], {}).get("trial", 0) > now - 120, json.dumps(items)[:300])
finally:
    c.clean()
fake_harness.finish()
