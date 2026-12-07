#!/usr/bin/env python3
# The new session of an interface (Ctrl+T: the terminal and the window send its form to the action new_session, the web page and the app
# spawn): no folder, a neutral annex in a scratch folder of its own (<data dir>/scratch/<id>, a new one each time, kept when it closes); a
# global without a folder in the home; a sub-session / sub-global under the parent chosen, in its folder; a kind against the rules refused;
# "folder [backend]" typed still works.
# Usage: tests/new_session_form.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Ctrl+T: kind, parent, scratch folder."""
import json
import os
import fake_harness
from fake_harness import Core, check

CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n[sessions]\nsession_policy = "parent-child"\n'
c = Core("new-session-form", CONFIG, "fake_claude.py", enabled=True)
work = f"{c.T}/work"

def form(**values: str) -> dict:
    """The form of Ctrl+T sent like the terminal and the window send it."""
    return c.ask({"cmd": "action", "id": "new_session", "session": "g", "input": json.dumps(values)})

def made(answer: dict) -> dict:
    return c.listed((answer.get("data") or {}).get("focus", ""))

try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 20)
    scratch = f"{c.T}/data/scratch"

    one = made(form(cwd="", kind="session (annex)"))
    two = made(form(cwd="", kind="session (annex)"))
    check("no folder: an annex in a scratch folder of its own", one.get("kind") == "annex" and one.get("cwd", "").startswith(scratch + "/") and os.path.isdir(one.get("cwd", "")), str(one))
    check("           a new one each time", two.get("cwd") not in ("", one.get("cwd")) and two.get("name", "").startswith("scratch"), str(two))
    lead = made(form(cwd=work, kind="sub-global", parent="g · global (global)", name="lead"))
    check("a sub-global under the parent chosen", (lead.get("kind"), lead.get("parent"), lead.get("cwd")) == ("sub-global", "g", work), str(lead))
    sub = made(form(cwd="", kind="sub-session", parent=f"{lead.get('id')} · lead (sub-global)"))
    check("a sub-session without a folder: under it, in its folder", (sub.get("kind"), sub.get("parent"), sub.get("cwd")) == ("sub-session", lead.get("id"), work), str(sub))
    top = made(form(cwd="", kind="global", name="other-root"))
    check("a global without a folder: the home, a root", top.get("kind") == "global" and top.get("parent", "") == "" and top.get("cwd") == c.env.get("HOME", os.path.expanduser("~")), str(top))
    bad = form(cwd=work, kind="sub-session", parent=f"{sub.get('id')} · x")
    check("under a sub-session: refused", not (bad.get("data") or {}).get("focus") and "children" in json.dumps(bad), str(bad))
    typed = made(c.ask({"cmd": "action", "id": "new_session", "session": "g", "input": work}))
    check("typed folder: an annex there", (typed.get("kind"), typed.get("cwd")) == ("annex", work), str(typed))
    web = c.ask({"cmd": "spawn", "cwd": "", "name": "", "kind": "annex", "origin": "web"})
    page = c.listed((web.get("data") or {}).get("id", ""))
    check("the web page: the same", page.get("kind") == "annex" and page.get("cwd", "").startswith(scratch + "/"), str(web) + str(page))
    c.ask({"cmd": "close", "session": one.get("id")})
    check("closed: its scratch folder kept", os.path.isdir(one.get("cwd", "")))
finally:
    c.stop()
    c.clean()
fake_harness.finish()
