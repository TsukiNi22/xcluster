#!/usr/bin/env python3
# A change of the model, the effort, the permission mode or of a setting of the agents never sends a prompt again, idle or during a turn: the
# model live (set_model: the same agent), the effort / a restart at the end of the running turn (a new agent on the same conversation, the turn
# never dropped), a model claude refuses live: a new agent at the end of the turn; the prompts queued meanwhile go once, to the new agent. The
# global session the same way.
# Usage: tests/session/no_replay.py [path/to/xcluster]   (default: <repository>/xcluster)
"""No prompt sent twice by a change of settings."""
import json
import os
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n'
OURS = ["first one", "slow one", "slow two", "after two", "slow three", "slow four", "hello five", "slow six", "slow seven", "slow global"]
c = Core("no-replay", CONFIG, "fake_claude.py", {"FAKE_CLAUDE_DELAY": "3"}, enabled=True)

def sent(text: str) -> int:
    """How many times the agents were given this prompt."""
    return sum(json.dumps(text)[1:-1] in p for p in c.prompts())

def agent_lines() -> list:
    """The agents started (an ARGV of a conversation: not the `auth status` checks of the core)."""
    return [line for line in c.log().splitlines() if line.startswith("ARGV ") and "stream-json" in line]

def agents() -> int:
    return len(agent_lines())

def last_argv() -> list:
    lines = agent_lines()
    return json.loads(lines[-1][5:]) if lines else []

def state(sid: str) -> str:
    return c.listed(sid).get("state", "")

def turn(sid: str, text: str) -> None:
    """A slow prompt sent, the session seen working on it."""
    c.ask({"cmd": "send", "session": sid, "text": text})
    c.wait(lambda: sent(text) >= 1 and state(sid) == "working", 10, 0.1)

try:
    c.start()
    c.wait(lambda: state("g") == "idle", 20)
    sid = c.spawn("s", "first one")
    c.wait(lambda: sent("first one") == 1 and state(sid) == "idle", 20)
    base = agents()

    # the model, idle: live, the same agent
    c.ask({"cmd": "model", "session": sid, "model": "sonnet"})
    c.wait(lambda: "SET_MODEL sonnet" in c.log(), 5, 0.1)
    check("model, idle: asked live (set_model)", "SET_MODEL sonnet" in c.log(), c.log()[-400:])
    check("      the same agent, nothing sent", agents() == base and sent("first one") == 1, f"{agents()} {base} {c.prompts()}")

    # the model, during a turn: live, the turn goes on, its prompt once
    turn(sid, "slow one")
    c.ask({"cmd": "model", "session": sid, "model": "opus"})
    check("model, working: asked live during the turn", c.wait(lambda: "SET_MODEL opus" in c.log(), 2.5, 0.1), c.log()[-400:])
    check("      the turn still running", state(sid) == "working", state(sid))
    c.wait(lambda: state(sid) == "idle", 15)
    check("      its prompt once, the same agent", sent("slow one") == 1 and agents() == base, f"{c.prompts()} {agents()}")

    # the effort, idle: a new agent at once, on the same conversation, nothing sent
    c.ask({"cmd": "model", "session": sid, "effort": "low"})
    c.wait(lambda: agents() == base + 1, 10, 0.1)
    argv = last_argv()
    check("effort, idle: a new agent with it (and the model taken live)", "--effort" in argv and "low" in argv and "opus" in argv, str(argv))
    check("      nothing sent again", sent("first one") == 1 and sent("slow one") == 1, str(c.prompts()))
    c.wait(lambda: state(sid) == "idle", 10)

    # the effort, during a turn: at its end; a prompt queued meanwhile goes once, to the new agent
    turn(sid, "slow two")
    c.ask({"cmd": "model", "session": sid, "effort": "high"})
    check("effort, working: told it waits for the end of the turn", any("end of its running turn" in t for t in c.told(sid)), str(c.told(sid)[-3:]))
    c.ask({"cmd": "send", "session": sid, "text": "after two"})
    check("      the turn not dropped (no new agent during it)", agents() == base + 1 and state(sid) == "working", f"{agents()} {state(sid)}")
    c.wait(lambda: sent("after two") == 1 and state(sid) == "idle", 25)
    log = c.log()
    check("      then a new agent with it", agents() == base + 2 and "high" in last_argv(), str(last_argv()))
    check("      the queued prompt once, after the new agent", sent("after two") == 1 and log.rfind(agent_lines()[-1]) < log.find("after two"), log[-600:])
    check("      the prompt of the turn once", sent("slow two") == 1, str(c.prompts()))
    check("      told when it was applied", any("applied at the end of its turn" in t for t in c.told(sid)), str(c.told(sid)[-3:]))

    # the permission mode, during a turn and idle: live, nothing sent
    turn(sid, "slow three")
    c.ask({"cmd": "mode", "session": sid, "mode": "plan"})
    c.wait(lambda: state(sid) == "idle", 15)
    c.ask({"cmd": "mode", "session": sid, "mode": "default"})
    check("permission mode, working then idle: no new agent, its prompt once", agents() == base + 2 and sent("slow three") == 1, f"{agents()} {c.prompts()}")

    # a setting of the agents (a note), during a turn and idle: nothing sent again
    turn(sid, "slow four")
    c.ask({"cmd": "settings_set", "section": "agent", "key": "work_method", "value": "tasks-verify"})
    c.wait(lambda: state(sid) == "idle", 15)
    c.ask({"cmd": "settings_set", "section": "agent", "key": "question_count", "value": "6"})
    c.ask({"cmd": "send", "session": sid, "text": "hello five"})
    c.wait(lambda: sent("hello five") == 1 and state(sid) == "idle", 15)
    check("settings notes, working then idle: each prompt once", sent("slow four") == 1 and sent("hello five") == 1, str(c.prompts()[-4:]))

    # a setting taken at the start (a restart asked during a turn): at its end, its prompt once
    c.ask({"cmd": "settings_set", "section": "agent", "key": "workflow", "value": "true"})
    turn(sid, "slow six")
    started = agents()
    c.ask({"cmd": "restart_behind", "apply": True})
    c.wait(lambda: agents() > started, 30, 0.3)
    check("restart for a setting, working: done once idle, its prompt once", agents() > started and sent("slow six") == 1, f"{agents()} {c.prompts()[-3:]}")

    # a model claude refuses live: a new agent on it at the end of the turn
    c.wait(lambda: state(sid) == "idle", 15)
    open(os.path.join(c.T, "setmodel.error"), "w", encoding="utf-8").close()
    turn(sid, "slow seven")
    before = agents()
    c.ask({"cmd": "model", "session": sid, "model": "haiku"})
    c.wait(lambda: "SET_MODEL haiku" in c.log(), 5, 0.1)
    check("model refused live: no new agent during the turn", agents() == before and state(sid) == "working", f"{agents()} {state(sid)}")
    c.wait(lambda: agents() > before, 20, 0.2)
    check("      a new agent on it after the turn", "haiku" in last_argv(), str(last_argv()))
    check("      its prompt once", sent("slow seven") == 1, str(c.prompts()[-3:]))
    os.remove(os.path.join(c.T, "setmodel.error"))

    # the global session: a model live and a restart asked during its turn
    turn("g", "slow global")
    before = agents()
    c.ask({"cmd": "model", "session": "g", "model": "sonnet"})
    c.ask({"cmd": "restart_global"})
    check("global, working: the restart waits for the end of its turn", agents() == before and state("g") == "working", f"{agents()} {state('g')}")
    c.wait(lambda: agents() > before, 20, 0.2)
    check("      then a new agent, its prompt once", agents() > before and sent("slow global") == 1, f"{agents()} {c.prompts()[-3:]}")

    twice = [t for t in OURS if sent(t) > 1]
    check("no prompt given twice", not twice, str(twice))
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
