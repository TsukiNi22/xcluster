#!/usr/bin/env python3
# A permission of a grandchild (global > sub-global > sub-session) under the parent-child policy: the sub-global is told and decides it
# with session_allow (only the requests it was given, never "always"); a session made a sub-global gets the tool at once.
# Usage: tests/session/grandchild_permission.py [path/to/xcluster]   (default: <repository>/xcluster)
"""A permission of a grandchild goes to its parent, who answers it."""
import json
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("grandchild-perm", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n[sessions]\nsession_policy = "parent-child"\n',
         "fake_claude_block.py", enabled=True)

def data(request: dict) -> dict:
    return c.ask(request).get("data") or {}

def refused(answer_: dict) -> bool:
    return not answer_.get("ok", True) or "error" in answer_

def allow(owner: str, session: str, request_id: str, behavior: str = "allow") -> dict:
    return c.ask({"cmd": "allow", "origin": "sub", "owner": owner, "tool": "session_allow", "session": session, "request_id": request_id,
                  "behavior": behavior})

def pending(session: str) -> str:
    return next((p.get("request_id", "") for p in data({"cmd": "status", "session": session}).get("permissions", [])), "")

def told(session: str) -> str:
    return json.dumps(data({"cmd": "read", "session": session}))

def tools(owner: str) -> set:
    return set(data({"cmd": "sub_tools", "origin": "sub", "owner": owner}).get("tools", []))

try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 20)
    lead = c.spawn("lead", kind="sub-global", origin="mcp")  # made by the global session: its child
    other = c.spawn("other", kind="sub-global", origin="mcp")
    child = c.spawn("child", parent=lead, mode="auto")
    c.wait(lambda: all(c.listed(s).get("state") == "idle" for s in (lead, other, child)), 20)
    check("the tree", c.listed(child).get("parent") == lead and c.listed(lead).get("parent") == "g", str([c.listed(lead), c.listed(child)]))
    check("a sub-global has session_allow", "session_allow" in tools(lead) and "session_allow" not in tools(child), str(sorted(tools(lead))))

    c.ask({"cmd": "send", "session": child, "text": "perm me"})
    check("the permission of the grandchild raised", c.wait(lambda: bool(pending(child)), 15))
    request_id = pending(child)
    check("      its parent told", c.wait(lambda: "[permission request" in told(lead) and request_id in told(lead), 15), told(lead)[-400:])
    check("      not the global session", "[permission request" not in told("g"), told("g")[-400:])
    check("another sub-global refused", refused(allow(other, child, request_id)) and pending(child) == request_id)
    check("a rule for good refused", refused(allow(lead, child, request_id, "always")) and pending(child) == request_id)
    check("a request it was not given refused", refused(allow(lead, child, "perm-0")))
    answered = allow(lead, child, request_id)
    check("its parent answers it", not refused(answered) and c.wait(lambda: not pending(child), 15), json.dumps(answered))
    check("      the agent got allow", c.wait(lambda: '"behavior": "allow"' in c.log() or '"behavior":"allow"' in c.log(), 15), c.log()[-400:])

    plain = c.spawn("plain", origin="mcp")
    c.wait(lambda: c.listed(plain).get("state") == "idle", 20)
    check("a plain sub-session has no session_allow", "session_allow" not in tools(plain), str(sorted(tools(plain))))
    c.ask({"cmd": "promote", "session": plain})
    check("made a sub-global: the tool follows", c.wait(lambda: "session_allow" in tools(plain), 10), str(sorted(tools(plain))))
finally:
    c.stop()
    c.clean()
fake_harness.finish()
