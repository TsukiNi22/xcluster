#!/usr/bin/env python3
# The popup of an action says what it does: its two keys name their verbs (never a bare "run", never "cancel" to leave a cancel), the field asks
# the reason of that very action and only when somebody gets it, and the session that made it reads the reason, or that there is none.
# Usage: tests/ui/action_popup.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Action popups name their verb, and the reason of a cancel reaches who made it."""
import json

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

c = Core("popup", '[commands]\nclaude = "{AGENT}"\n[ui]\nnotify = false\nmachine_days = 0\n[agent]\nsub_schedules = true\n', "fake_claude.py")

def actions(filter_: str = "") -> list:
    return c.ask({"cmd": "actions", "session": "g", "filter": filter_}).get("data") or []

def popup(aid: str) -> dict:
    return c.ask({"cmd": "popup", "id": aid}).get("data") or {}

def logged(text: str) -> str:
    return json.dumps(text)[1:-1]  # as the fake agent writes its prompts

def reached(what: str) -> bool:
    return c.wait(lambda: any(logged(what) in p for p in c.prompts()), 20)

def made(kind: str, text: str, owner: str = "") -> str:
    request: dict = {"cmd": f"{kind}_add", "prompt": text, "text": text, "target": "nobody-here", "when": "+2h"}
    if owner:
        request.update(origin="sub", owner=owner, tool=f"{kind}_add", target="")  # its own session
    if owner and kind == "task":
        request["on_event"] = {"type": "file", "path": f"{c.T}/never"}  # kept waiting: a file never there
    data = c.ask(request).get("data")
    return data.get("id", "") if isinstance(data, dict) else str(data or "")

c.start("--no-global")
try:
    sid = c.spawn("maker", "hello")
    check("the session", c.wait(lambda: c.listed(sid).get("state") == "idle", 15), json.dumps(c.listed(sid))[:300])

    # ---- every popup of the palette has a verb of its own
    every = [a for a in actions() if a.get("input")]
    check("actions with a popup", len(every) > 3, str(len(every)))
    generic = [a["id"] for a in every if a.get("popup", {}).get("enter", "") in ("", "run", "confirm")]
    check("none of the palette falls back to a generic key", not generic, str(generic))

    # ---- a task and a schedule of a session: the verb, the question, who gets it
    task = made("task", "tidy the old logs", sid)
    mine = made("task", "a task of the user")
    wake = made("schedule", "look at the build", sid)
    check("made", bool(task and mine and wake), f"{task} {mine} {wake}")
    listed = [a for a in actions(f"pick:task:{task}") + actions(f"pick:sched:{wake}") if a.get("input")]
    by_id = {a["id"]: a.get("popup", {}) for a in listed}
    for aid, verb, name in ((f"task_act:{task}:cancel", "cancel", task), (f"task_act:{task}:delete", "delete", task),
                            (f"sched_act:{wake}:cancel", "cancel", wake), (f"sched_act:{wake}:delete", "delete", wake)):
        p = by_id.get(aid, {})
        check(f"{aid}: its verb on the keys", p.get("enter") == f"{verb} {name}" and p.get("escape") == "keep it", json.dumps(p))
        check(f"{aid}: the field asks why", p.get("field") is True and p.get("label") == f"Why {verb} it? (optional)" and "maker" in p.get("receiver", "")
              and "leave empty" in p.get("placeholder", ""), json.dumps(p))
        check(f"{aid}: the item named, shown as destructive", name in p.get("title", "") and p.get("danger") is True and bool(p.get("effect")), json.dumps(p))
    p = popup(f"task_act:{mine}:cancel")
    check("nobody gets a reason: no field, a plain confirmation", p.get("field") is False and not p.get("label") and not p.get("receiver"), json.dumps(p))
    for aid, enter, escape in ((f"task_act:{task}:force", "run it now", "do not run"), (f"sched_act:{wake}:trigger", "run it now", "do not run"),
                               ("job_act:j1:kill", "kill j1", "let it run"), ("job_act:j1:stop", "stop j1", "let it run"),
                               (f"task_act:{task}:archive", f"archive {task}", "leave it listed"), ("delete_session:" + sid, "delete it for good", "keep it"),
                               (f"restore:{sid}", "restore it", "leave it archived"), ("purge_all", "empty the trash", "keep them")):
        p = popup(aid)
        check(f"{aid}: {enter} / {escape}", p.get("enter") == enter and p.get("escape") == escape, json.dumps(p))

    # ---- what who made it reads: the reason, or that there is none
    c.ask({"cmd": "task_act", "id": task, "action": "cancel", "reason": "not needed"})
    check("the reason quoted", reached(f'your task {task} ("tidy the old logs") was cancelled by the user, reason: "not needed"'), str(c.prompts()[-3:]))
    c.ask({"cmd": "schedule_act", "id": wake, "action": "cancel"})
    check("no reason: said", reached(f'your schedule {wake} ("look at the build") was cancelled by the user, no reason given'), str(c.prompts()[-3:]))
    other = made("task", "a second one", sid)
    c.ask({"cmd": "task_act", "id": other, "action": "delete", "origin": "mcp"})
    check("by the global session: said", reached(f"your task {other} (\"a second one\") was deleted by the global session, no reason given"), str(c.prompts()[-3:]))
    own = made("task", "its own", sid)
    c.ask({"cmd": "task_cancel", "id": own, "origin": "sub", "owner": sid, "tool": "task_cancel"})
    check("its own cancel: not told back", not c.wait(lambda: any("its own" in p and "was cancelled" in p for p in c.prompts()), 2), str(c.prompts()[-3:]))

    # ---- a heavy job killed by the user
    for reason, said in (("", ", no reason given"), ("too long", ', reason: "too long"')):
        job = c.ask({"cmd": "job_add", "command": "sleep 60", "session": sid, "callback": True, "class": "custom"}).get("data") or {}
        c.wait(lambda: (c.ask({"cmd": "job_status", "id": job.get("id", "")}).get("data") or {}).get("state") == "running", 20)
        c.ask({"cmd": "job_kill", "id": job.get("id", ""), "reason": reason})
        check(f"the job killed, told{said}", c.wait(lambda: any(f"[job {job.get('id')} killed by user]" in p and logged(said) in p for p in c.prompts()), 20),
              str(c.prompts()[-3:]) + json.dumps(job)[:200])
finally:
    c.clean()
finish()
