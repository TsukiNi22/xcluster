#!/usr/bin/env python3
# The popup of the autonomous mode: it opens with no notice over it, the option equal to the setting marked (default) on every question and
# following the settings live, the controls nothing handles there off, a free text read by an agent which gives back values only, applied once
# the user confirmed them; a busy session or no agent said, the choices still usable.
# Usage: tests/ask/autonomous_popup.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The activation popup of the autonomous mode."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

PERMISSIONS = "The permissions the sessions ask (tools, commands)?"

c = Core("autopopup", '[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_ask.py")

def popup(**request: object) -> dict:
    """The popup shown, after one action on it (none: as it is)."""
    return c.ask({"cmd": "ask", **request}).get("data") or {}

def vet(question: int, text: str) -> str:
    """A text typed on the Other of a question, as a window sends it: why it is not taken ("": taken)."""
    return popup(action="vet", question=question, text=text).get("why", "")

def marked() -> list:
    """The labels marked (default), by question."""
    return [[o["label"] for o in q["options"] if o.get("default")] for q in popup().get("questions", [])]

def said() -> str:
    return " | ".join(line["text"] for line in popup().get("chat", []))

def state() -> dict:
    return c.ask({"cmd": "autonome"}).get("data") or {}

def activate(sid: str) -> dict:
    data = c.ask({"cmd": "slash", "session": sid, "text": "/autonome"}).get("data") or {}
    c.wait(lambda: popup().get("request_id", "").startswith("core-q"), 10)
    return data

try:
    c.start("--no-global")
    sid = c.spawn("reader", "hello")
    check("the session", c.wait(lambda: c.listed(sid).get("state") == "idle", 15), str(c.listed(sid))[:300])

    done = activate(sid)
    check("/autonome: its popup alone, no notice over it", not done.get("message") and not done.get("ui") and popup().get("session") == sid, str(done)[:300])
    check("one default per question: the settings", [len(m) for m in marked()] == [1] * 6 and marked()[1] == ["global"] and marked()[5] == ["no limit"], str(marked()))
    check("no control nothing handles there", popup().get("supports") == [], str(popup().get("supports")))
    popup(action="global")
    popup(action="chat", text="what is this?")
    popup(action="note", question=1, option=0, text="a note")
    now = popup()
    check("      chat, global, notes: nothing done", not now.get("global") and not now.get("chat") and not now.get("notes"), str(now)[:500])

    c.ask({"cmd": "settings_set", "section": "autonome", "key": "permissions", "value": "deny"})
    check("a setting changed: the other option marked", c.wait(lambda: marked()[1] == ["deny"], 5) and len(marked()[1]) == 1, str(marked()))
    c.ask({"cmd": "settings_set", "section": "autonome", "key": "permissions", "value": "global"})
    check("      and back", c.wait(lambda: marked()[1] == ["global"], 5), str(marked()))

    check("a number checked", "a number" in vet(5, "a lot"), vet(5, "a lot"))
    check("a window checked", "not a window" in vet(0, "whenever"), vet(0, "whenever"))
    check("an option typed: taken as it is", vet(1, "Deny") == "" and not popup().get("reading"), str(popup())[:300])
    refused = c.ask({"cmd": "allow", "session": sid, "request_id": popup()["request_id"], "answers": {PERMISSIONS: "refuse them all"}})
    check("a free text answered directly: refused, nothing applied", refused.get("ok") is False and state().get("on") is False and popup().get("request_id"),
          str(refused)[:300])

    check("a free text: given to the session, said", "being read" in vet(1, "refuse them all"), said())
    check("      its values preselected, the text told", c.wait(lambda: popup().get("answers", {}).get(PERMISSIONS) == "deny" and not popup().get("reading"), 20)
          and "interpreted from: refuse them all" in said(), said() + str(popup().get("answers")))
    check("      nothing applied before the user confirms", state().get("on") is False and popup().get("review") is True, str(state())[:300])
    check("      the agent got the questions and the text", any("values to read, not a task" in p and "refuse them all" in p for p in c.prompts()), str(c.prompts())[-600:])

    check("      the turn of the reading ended, the popup open: idle", c.wait(lambda: c.listed(sid).get("state") == "idle", 20), str(c.listed(sid))[:300])
    check("a text with no value: said, the choices stay","being read" in vet(1, "gibberish") and c.wait(lambda: "no usable value" in said(), 20)
          and popup().get("request_id", "").startswith("core-q"), said())

    popup(action="reader")
    check("the reader changed in the popup", popup().get("by_global") is True, str(popup().get("by_global")))
    check("      no agent: said", "no agent to read it" in vet(1, "as you like") and not popup().get("reading"), said())
    popup(action="reader")

    answers = {q["question"]: popup().get("answers", {}).get(q["question"]) or next(o["label"] for o in q["options"] if o.get("default")) for q in popup()["questions"]}
    answers[PERMISSIONS] = "deny"
    c.ask({"cmd": "allow", "session": sid, "request_id": popup()["request_id"], "answers": answers})
    check("confirmed by the user: on", c.wait(lambda: state().get("on") is True, 10) and state().get("options", {}).get("permissions") == "deny", str(state())[:500])
    c.ask({"cmd": "autonome", "action": "stop", "confirm": "quit"})

    busy = c.spawn("busy", "swallow me")
    check("a busy session", c.wait(lambda: c.listed(busy).get("state") == "working", 15), str(c.listed(busy))[:300])
    activate(busy)
    check("      its popup: busy said, the choices stay", "is busy" in vet(1, "refuse them all") and popup().get("session") == busy and not popup().get("reading"), said())
    popup(action="decline")
    check("      declined: not started", not c.wait(lambda: state().get("on") is True, 2), str(state())[:300])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
finish()
