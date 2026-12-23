#!/usr/bin/env python3
# A change of a setting that drives the agents told to the sessions it concerns ([agent] change_notes): hidden at the next step of a turn
# running, hidden with the next prompt, one line in the transcript (line), a setting taken at the start only: the session started again
# (Settings > Overview > Restart), the Overview page tells the state of each session and the notes given.
# Usage: tests/agent/change_notes.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The changes of settings told to the sessions."""
import json
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

AGENT = {"FAKE_WRITE": "1", "FAKE_TOOL": "2.5", "FAKE_STEPS": "3"}
MARK = "<xcluster-settings-change>"

def overview(c: Core) -> dict:
    """Settings > Overview: its rows by key."""
    return {s.get("key"): s for s in c.ask({"cmd": "settings_get", "section": "overview"}).get("data") or []}

def shown(c: Core, sid: str) -> str:
    """What the transcript shows as typed or told (user and system rows; the fake agent repeats in its answer what it read)."""
    rows = [json.loads(line) for line in c.session_log(sid).splitlines() if line.strip()]
    return "\n".join(r.get("text", "") for r in rows if r.get("kind") in (0, 5))

def midturn(log: str) -> str:
    """What was taken at a step of a turn (the first note)."""
    at = log.find("MIDTURN " + MARK)
    return log[at:at + 1500] if at >= 0 else ""

c = Core("change-notes", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_steps.py", AGENT)
try:
    c.start("--no-global")
    before = overview(c).get("ov_summary", {}).get("value", "")  # the test config itself differs from the defaults (its policy, its language...)
    changed = lambda text: int(text.split(" settings · ")[1].split(" changed")[0]) if " settings · " in text else -1
    sid = c.spawn("steps", "use a tool")
    c.wait(lambda: "STEP 1" in c.log(), 15, 0.1)
    c.ask({"cmd": "settings_set", "section": "agent", "key": "work_method", "value": "tasks-verify"})
    c.wait(lambda: midturn(c.log()) != "", 12, 0.2)
    taken = midturn(c.log())
    check("a turn running: the change taken at its next step", "tasks-verify" in taken and "Work method" in taken, c.log()[-1500:])
    check("      its regenerated part of the system prompt with it", "global checks" in taken or "pass" in taken, taken[:800])
    c.wait(lambda: c.listed(sid).get("state") == "idle", 30, 0.2)
    glance = overview(c).get("ov_summary", {}).get("value", "")
    check("Overview at a glance: 1 setting more changed", changed(glance) == changed(before) + 1 and changed(before) >= 0 and glance.endswith(" notes"), f"{before} -> {glance}")
    check("      hidden: nothing in the transcript", MARK not in shown(c, sid) and "told:" not in shown(c, sid), shown(c, sid)[-800:])

    c.ask({"cmd": "settings_set", "section": "agent", "key": "question_count", "value": "6"})
    c.wait(lambda: overview(c).get("ovs:" + sid, {}).get("value", "").startswith("a note waits"), 8, 0.2)
    check("idle: a note waits for its next prompt (Overview)", overview(c).get("ovs:" + sid, {}).get("value", "").startswith("a note waits"), str(overview(c).get("ovs:" + sid)))
    c.ask({"cmd": "send", "session": sid, "text": "hello there"})
    c.wait(lambda: any("hello there" in p for p in c.prompts()), 15, 0.2)
    log = c.log()
    at = log.rfind("PROMPT " + MARK)
    check("      given with the prompt, before its text", at >= 0 and "6" in log[at:at + 2000] and log.find("hello there", at) > at, log[-1500:])
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20, 0.2)
    c.wait(lambda: overview(c).get("ovs:" + sid, {}).get("value", "") == "up to date", 5, 0.2)
    rows = overview(c)
    check("Overview: the session up to date, the notes logged", rows.get("ovs:" + sid, {}).get("value") == "up to date"
          and sum(k.startswith("ovn:") for k in rows) >= 2, str(list(rows))[:600])
    check("      a gap from the default marked", "✱ default" in rows.get("ov:agent.work_method", {}).get("value", ""), str(rows.get("ov:agent.work_method")))

    c.ask({"cmd": "settings_set", "section": "agent", "key": "change_notes", "value": "line"})
    c.ask({"cmd": "settings_set", "section": "agent", "key": "question_options", "value": "5"})
    c.wait(lambda: overview(c).get("ovs:" + sid, {}).get("value", "").startswith("a note waits"), 8, 0.2)
    c.ask({"cmd": "send", "session": sid, "text": "again"})
    c.wait(lambda: "told:" in shown(c, sid), 15, 0.2)
    check("line: one line in the transcript, not the note", "told:" in shown(c, sid) and MARK not in shown(c, sid), shown(c, sid)[-800:])
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20, 0.2)

    c.ask({"cmd": "settings_set", "section": "agent", "key": "workflow", "value": "true"})
    c.wait(lambda: "behind" in overview(c).get("ovs:" + sid, {}).get("value", ""), 8, 0.2)
    check("taken at the start only: the session behind (its cache warm: left)", "behind" in overview(c).get("ovs:" + sid, {}).get("value", ""),
          str(overview(c).get("ovs:" + sid)))
    plan = c.ask({"cmd": "restart_behind", "apply": True}).get("data") or {}
    check("      Restart: its cost told", plan.get("sessions") == 1 and "tokens" in plan.get("message", ""), str(plan))
    c.wait(lambda: any("started again" in t for t in c.told(sid)), 20, 0.3)
    check("      started again (same conversation)", any("started again" in t for t in c.told(sid)), str(c.told(sid)))
    c.wait(lambda: "behind" not in overview(c).get("ovs:" + sid, {}).get("value", "behind"), 8, 0.2)
    check("      then not behind any more", "behind" not in overview(c).get("ovs:" + sid, {}).get("value", "behind"), str(overview(c).get("ovs:" + sid)))
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
