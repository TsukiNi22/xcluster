#!/usr/bin/env python3
# The autonomous mode (the user away): a question of a session answered with its recommended option (a hypothesis in the recap), a permission
# denied with "user away" (permissions deny) or allowed (allow), quitting refused without its second confirmation, the recap at the return,
# its state kept by the core; without a global session the questions / permissions meant for it fall back (recommended / denied).
# Usage: tests/autonome.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The autonomous mode."""
import fake_harness
from fake_harness import Core, check

c = Core("autonome", '[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_ask.py")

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
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
