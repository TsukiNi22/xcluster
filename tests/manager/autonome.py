#!/usr/bin/env python3
# The autonomous mode (the user away): a question of a session answered with its recommended option (a hypothesis in the recap), a permission
# denied with "user away" (permissions deny) or allowed (allow), quitting refused without its second confirmation, the recap at the return,
# its state kept by the core; without a global session the questions / permissions meant for it fall back (recommended / denied).
# Its activation popup (6 questions, the user's only), a schedule each night, a sub-session never scheduling it.
# Usage: tests/manager/autonome.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The autonomous mode."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("autonome", '[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[agent]\nsub_schedules = true\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_ask.py")

def state() -> dict:
    """The state of the mode as the interfaces read it."""
    return c.ask({"cmd": "autonome"}).get("data") or {}

try:
    c.start("--no-global")
    check("off at the start", state().get("on") is False, str(state()))
    started = c.ask({"cmd": "autonome", "action": "start", "options": {"permissions": "deny", "questions": "later", "minutes": 120}})
    check("on: the options of its popup over the settings", bool(started.get("ok")) and (started.get("data") or {}).get("on") is True
          and (started.get("data") or {}).get("options", {}).get("permissions") == "deny" and (started.get("data") or {}).get("until", 0) > 0, str(started)[:400])
    bad = c.ask({"cmd": "autonome", "action": "start", "options": {"permissions": "maybe"}})
    check("      already on: said, nothing changed", (bad.get("data") or {}).get("message", "").startswith("the autonomous mode is already on"), str(bad)[:300])

    asker = c.spawn("asker", "ask me")
    check("a question: its recommended option taken", c.wait(lambda: '"red"' in c.log() and "\"answers\"" in str(c.prompts()), 20), c.log()[-800:])
    check("      counted, a hypothesis for the recap", c.wait(lambda: state().get("counts", {}).get("answered") == 1 and len(state().get("hypotheses", [])) == 1, 5),
          str(state())[:500])
    perm = c.spawn("perm", "perm me")
    check("a permission: denied, the agent told the user is away", c.wait(lambda: "The user is away" in c.log() and '"deny"' in c.log(), 20), c.log()[-800:])
    check("      counted, logged with its rule", c.wait(lambda: state().get("counts", {}).get("denied") == 1
          and any(l.get("rule", "").startswith("permissions deny") for l in state().get("log", [])), 5), str(state())[:600])

    refused = c.ask({"cmd": "autonome", "action": "stop"})
    check("quit without its second confirmation: refused", refused.get("ok") is False and state().get("on") is True, str(refused)[:300])
    refused = c.ask({"cmd": "autonome", "action": "stop", "confirm": "quit", "origin": "mcp"})
    check("      never by a tool of the global session", refused.get("ok") is False and state().get("on") is True, str(refused)[:300])
    done = c.ask({"cmd": "autonome", "action": "stop", "confirm": "quit"})
    recap = (done.get("data") or {}).get("recap", "")
    check("quit (confirmed twice): its recap", "1 denied" in recap and "1 question(s) answered" in recap and "Hypotheses taken" in recap and "-> red" in recap, recap)
    check("      off", state().get("on") is False and "recap" in state().get("last", {}), str(state())[:300])

    c.ask({"cmd": "autonome", "action": "start", "options": {"permissions": "allow"}})
    c.ask({"cmd": "send", "session": perm, "text": "perm me"})
    check("permissions allow: allowed", c.wait(lambda: any('"allow"' in l and "perm-1" in l for l in c.log().splitlines()[-6:]) and state().get("counts", {}).get("allowed") == 1, 20), c.log()[-600:])
    c.ask({"cmd": "autonome", "action": "stop", "confirm": "quit"})

    def popup() -> dict:
        data = c.ask({"cmd": "status", "session": perm}).get("data") or {}
        return next((p for p in data.get("permissions", []) if p.get("request_id", "").startswith("core-q")), {})

    def activate() -> dict:
        c.wait(lambda: c.listed(perm).get("state") == "idle", 20)
        c.ask({"cmd": "slash", "session": perm, "text": "/autonome"})
        c.wait(lambda: bool(popup()), 10)
        return popup()

    def answer(rid: str, chosen: dict, **more: str) -> dict:
        questions = popup().get("questions", [])
        answers = {q["question"]: chosen.get(q["header"], q["options"][0]["label"]) for q in questions}
        return c.ask({"cmd": "allow", "session": perm, "request_id": rid, "answers": answers, **more})

    asked = activate()
    questions = asked.get("questions", [])
    check("/autonome: its activation popup, not on yet", [q.get("header") for q in questions] == ["Window", "Permissions", "Models", "Questions", "Global asks",
          "Retries"] and state().get("on") is False, str([state().get("on")] + [q.get("header") for q in questions]))
    drawn = lambda: (c.ask({"cmd": "ask"}).get("data") or {}).get("questions", [])  # the popup marks its settings, not the request
    c.wait(lambda: any(o.get("default") for o in (drawn() or [{}, {"options": []}])[1].get("options", [])), 10)
    marked = [[o["label"] for o in q["options"] if o.get("default")] for q in drawn()]
    check("     each question: its setting marked", marked[1] == ["global"] and marked[3] == ["later"], str(marked))
    refused = answer(asked["request_id"], {}, origin="mcp")
    check("     never answered by a tool of the global session", refused.get("ok") is False and state().get("on") is False, str(refused)[:300])
    c.ask({"cmd": "allow", "session": perm, "request_id": asked["request_id"], "behavior": "deny"})
    check("     declined: not started", not c.wait(lambda: state().get("on") is True, 2), str(state())[:300])
    answer(activate()["request_id"], {"Window": "90m", "Permissions": "deny", "Retries": "3"})
    check("     answered: on with what was chosen", c.wait(lambda: state().get("on") is True, 10) and state().get("options", {}).get("permissions") == "deny"
          and state().get("options", {}).get("retries") == 3 and 5000 < state().get("until", 0) - state().get("since", 0) <= 5400, str(state())[:600])
    c.ask({"cmd": "autonome", "action": "stop", "confirm": "quit"})

    said = c.ask({"cmd": "slash", "session": perm, "text": "/autonome every=23:00-08:00 nights=3 permissions=deny"})
    made = c.ask({"cmd": "schedule_list"}).get("data") or []
    night = next((w for w in made if w.get("action") == "autonome"), {})
    check("every night: a schedule of 3 runs, not on now", night.get("cron") == "0 23 * * *" and night.get("max_runs") == 3 and state().get("on") is False,
          str(said)[:300] + str(made)[:600])
    refused = c.ask({"cmd": "schedule_add", "origin": "sub", "owner": perm, "action": "autonome", "when": "+1h", "permissions": "allow"})
    check("     never scheduled by a sub-session", refused.get("ok") is False, str(refused)[:300])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
