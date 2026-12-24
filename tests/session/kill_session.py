#!/usr/bin/env python3
# /kill-session: a hung agent that ignores SIGTERM and every interrupt is stopped by force, its own processes with it (a detached one listed, left
# alive); the session stays open, its queue held for the user; the next prompt starts it again. In the autonomous mode a silent agent is stopped and
# started again by itself.
# Usage: tests/session/kill_session.py [path/to/xcluster]   (default: <repository>/xcluster)
"""A forced stop that always works, and a session that stays open."""
import os
import signal
import subprocess
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

c = Core("kill", '[commands]\nclaude = "{AGENT}"\n[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n', "fake_claude_hang.py",
         env={"XCLUSTER_TEST": "1", "XCLUSTER_TEST_SILENT_MS": "4000"})

def data(sid: str) -> dict:
    return c.ask({"cmd": "status", "session": sid}).get("data") or {}

def state(sid: str) -> str:
    return data(sid).get("state", "")

def alive(pid: int) -> bool:
    try:
        with open(f"/proc/{pid}/stat", encoding="utf-8") as f:
            return f.read().rsplit(")", 1)[1].split()[0] != "Z"
    except OSError:
        return False

def hung() -> list:
    return [[int(x) for x in line.split()[1:]] for line in c.log().splitlines() if line.startswith("HUNG ")]

def sent(text: str) -> bool:
    return any(text in p for p in c.prompts())

survivors = []
c.start("--no-global")
try:
    sid = c.spawn("stuck")
    c.wait(lambda: state(sid) == "idle", 10)

    c.ask({"cmd": "send", "session": sid, "text": "hang me"})
    c.wait(lambda: len(hung()) == 1, 10)
    agent, child, detached = hung()[0]
    survivors.append(detached)
    c.ask({"cmd": "send", "session": sid, "text": "queued one"})
    refused = c.ask({"cmd": "kill_session", "session": sid, "origin": "sub", "owner": sid})
    check("a sub-session may not force a stop", not refused.get("ok") and alive(agent), str(refused)[:300])
    said = (c.ask({"cmd": "kill_session", "session": sid}).get("data") or {}).get("message", "")
    check("stopped by force, told", "stopped by force" in said and "queue held" in said, said)
    check("the agent and its command ended, though they ignore SIGTERM", c.wait(lambda: not alive(agent) and not alive(child), 5), f"{alive(agent)} {alive(child)}")
    check("the detached one left running, listed", alive(detached) and str(detached) in said, said)
    check("the session open, idle, stopped by the user", c.wait(lambda: state(sid) == "idle", 5) and c.listed(sid) != {}, state(sid))
    time.sleep(1.5)
    check("its queued prompt held", not sent("queued one"), c.log()[-500:])
    c.ask({"cmd": "send", "session": sid, "text": "from an agent", "origin": "mcp"})
    time.sleep(1.5)
    check("a prompt of an agent held too", not sent("from an agent") and not sent("queued one"), c.log()[-500:])
    c.ask({"cmd": "send", "session": sid, "text": "from the user"})
    check("the user's prompt starts it again, the queue flows", c.wait(lambda: all(sent(t) for t in ("from the user", "queued one", "from an agent"))
          and state(sid) == "idle", 20), c.log()[-600:])

    other = c.spawn("other")
    c.wait(lambda: state(other) == "idle", 10)
    c.ask({"cmd": "kill_session", "session": sid})
    said = (c.ask({"cmd": "kill_session", "session": sid}).get("data") or {}).get("message", "")
    check("asked again with no agent: said", "no agent was running" in said, said)
    c.ask({"cmd": "send", "session": other, "text": "still there"})
    check("the other session untouched", c.wait(lambda: sent("still there") and state(other) == "idle", 10), state(other))

    # --- the autonomous mode: a silent agent stopped and started again by itself
    c.ask({"cmd": "autonome", "action": "start", "options": {}})
    c.ask({"cmd": "send", "session": sid, "text": "hang me"})
    c.wait(lambda: len(hung()) == 2, 15)
    if len(hung()) == 2:
        agent, child, detached = hung()[1]
        survivors.append(detached)
        check("autonomous: the silent agent stopped by force", c.wait(lambda: not alive(agent) and not alive(child), 15), c.session_log(sid)[-600:])
        check("autonomous: started again", c.wait(lambda: state(sid) == "idle" and sum("continue" in p.lower() for p in c.prompts()) > 0, 20),
              f"{state(sid)} {c.log()[-600:]}")
    else:
        check("autonomous: it hangs again", False, c.log()[-600:])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    for pid in survivors:  # only the ones this test started
        if alive(pid):
            os.kill(pid, signal.SIGKILL)
    if c.core is not None:
        c.core.terminate()
        try:
            c.core.wait(10)
        except subprocess.TimeoutExpired:
            c.core.kill()
finish()
