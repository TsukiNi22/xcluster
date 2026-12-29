#!/usr/bin/env python3
# The relay of the answers to the global session and the connectors of the sub-sessions: [agent] relay_batch (the answers of several sessions
# ending together: one prompt of the global session, one turn), relay_batch = 0 (each at once), sub_connectors (the claude.ai connectors in
# every sub-session: none taken away, none denied).
# Usage: tests/control/relay.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Answers relayed together, connectors in every sub-session."""
import json

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

AGENT = {"FAKE_CLAUDE_MCP": "claude.ai Gmail,claude.ai Canva,xcluster"}
CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[agent]\nrtk_hook = false\nrelay_batch = {BATCH}\nsub_connectors = {SUB}\n[commands]\nclaude = "{AGENT}"\n'

def run(batch: int, sub: bool) -> None:
    c = Core(f"relay{batch}", CONFIG.replace("{BATCH}", str(batch)).replace("{SUB}", "true" if sub else "false"), "fake_claude.py", AGENT, enabled=True)

    def idle(sid: str) -> bool:
        return c.listed(sid).get("state") == "idle"

    def asked(sid: str, text: str) -> None:
        c.ask({"cmd": "send", "session": sid, "text": text, "reply": True, "from": "global", "origin": "mcp"})

    def settings_of(sid: str) -> dict:
        starts = [json.loads(line[5:]) for line in c.log().splitlines() if line.startswith("ARGV ")]
        mine = [argv for argv in starts if any(a.endswith(f"/settings/{sid}.json") for a in argv)]
        if not mine:
            return {}
        with open(mine[-1][mine[-1].index("--settings") + 1], encoding="utf-8") as out:
            return json.load(out)

    try:
        c.start()
        c.wait(lambda: idle("g"), 20)
        a = c.spawn("ra", parent="g")
        b = c.spawn("rb", parent="g")
        c.wait(lambda: idle(a) and idle(b), 20)
        asked(a, "first job")
        asked(b, "second job")
        both = lambda: [p for p in c.prompts() if "[reply from ra" in p and "[reply from rb" in p]
        alone = lambda: [p for p in c.prompts() if ("[reply from ra" in p) != ("[reply from rb" in p)]
        if batch > 0:
            check(f"relay_batch = {batch}: two answers ending together, one prompt of the global session", c.wait(lambda: bool(both()), 20) and not alone(),
                  str(c.prompts())[-600:])
        else:
            check("relay_batch = 0: each answer at once, a prompt each", c.wait(lambda: len(alone()) >= 2, 20) and not both(), str(c.prompts())[-600:])
        if sub:
            w = (c.ask({"cmd": "spawn", "cwd": f"{c.T}/work", "name": "rw", "parent": "g", "connectors": ["Gmail"]}).get("data") or {}).get("id", "")
            c.wait(lambda: idle(w), 20)
            given = settings_of(w)
            check("sub_connectors: a sub-session given one connector keeps all of them (none denied, none taken away)",
                  "disableClaudeAiConnectors" not in given and not (given.get("permissions") or {}).get("deny"), json.dumps(given))
            check("     the plain sub-session too", "disableClaudeAiConnectors" not in settings_of(a), json.dumps(settings_of(a)))
    finally:
        c.clean()

def run_wait(rule: str, compact: bool) -> None:
    """A sub-session whose turn ends on a background job: its wait step relayed (all) or kept (session); compact_wait: compacted meanwhile."""
    config = CONFIG.replace("{BATCH}", "0").replace("{SUB}", "false").replace("[commands]", f'report_rule = "{rule}"\ncompact_wait = {"true" if compact else "false"}\n[commands]', 1)
    c = Core(f"relay{rule}", config, "fake_claude.py", {**AGENT, "FAKE_BG_STEP": "3", "FAKE_CLAUDE_CONTEXT": "200000", "XCLUSTER_CONTEXT_SECONDS": "1",
         "FAKE_CONTEXT_USAGE": json.dumps({"categories": [], "totalTokens": 200000, "maxTokens": 300000, "autoCompactThreshold": 267000})}, enabled=True)
    try:
        c.start()
        c.wait(lambda: c.listed("g").get("state") == "idle", 20)
        a = c.spawn("bw", parent="g")
        c.wait(lambda: c.listed(a).get("state") == "idle", 20)
        c.ask({"cmd": "send", "session": a, "text": "bgjob", "reply": True, "from": "global", "origin": "mcp"})
        relayed = lambda: [p for p in c.prompts() if "[reply from bw" in p]
        woken = lambda: [p for p in relayed() if "a turn woken up by its background task" in p and "still runs" not in p]
        check(f"report_rule = {rule}: the answer of the job's start relayed, the end of the job too", c.wait(lambda: bool(woken()), 40), str(relayed())[-600:])
        step = [p for p in relayed() if "bg step: still waiting" in p]
        if rule == "all":
            check("report_rule = all: the step of its wait relayed as well", bool(step), str(relayed())[-600:])
        else:
            check("report_rule = session: the step of its wait kept in the session", not step, str(relayed())[-600:])
        compacted = [p for p in c.prompts() if p.strip('"') == "/compact"]
        if compact:
            check("compact_wait: its context over half full while its job runs: compacted meanwhile", bool(compacted), str(c.prompts())[-400:])
        else:
            check("compact_wait off: never compacted by itself", not compacted, str(c.prompts())[-400:])
    finally:
        c.clean()

def run_todo() -> None:
    """The reply of a sub-session says what its task list still owes, and nothing when all is done."""
    c = Core("relaytodo", CONFIG.replace("{BATCH}", "0").replace("{SUB}", "false"), "fake_claude.py", AGENT, enabled=True)
    try:
        c.start()
        c.wait(lambda: c.listed("g").get("state") == "idle", 20)
        a = c.spawn("tw", parent="g")
        c.wait(lambda: c.listed(a).get("state") == "idle", 20)
        relayed = lambda: [p for p in c.prompts() if "[reply from tw" in p]
        c.ask({"cmd": "send", "session": a, "text": "todolist", "reply": True, "from": "global", "origin": "mcp"})
        check("todo state: its reply relayed", c.wait(lambda: len(relayed()) == 1, 30), str(c.prompts())[-600:])
        first = relayed()[-1] if relayed() else ""
        check("     with the items left open and the one removed before done, by name",
              "[todo: 1/2 done; open:" in first and "write docs" in first and "removed before done:" in first and "run tests" in first, first[-400:])
        waited = c.ask({"cmd": "wait", "session": a, "timeout": 5})
        check("     session_wait tells it too", "write docs" in json.dumps(waited), json.dumps(waited)[-400:])
        c.ask({"cmd": "send", "session": a, "text": "tododone", "reply": True, "from": "global", "origin": "mcp"})
        check("     all done: its second reply", c.wait(lambda: len(relayed()) == 2, 30), str(c.prompts())[-600:])
        check("     all done: nothing said of its list", "[todo:" not in (relayed()[-1] if len(relayed()) == 2 else "[todo:"), str(relayed())[-400:])
    finally:
        c.clean()

run(3, True)
run(0, False)
run_todo()
run_wait("session", True)
run_wait("all", False)
fake_harness.finish()
