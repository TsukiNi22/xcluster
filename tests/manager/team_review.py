#!/usr/bin/env python3
# A team of providers and the cross review ([policy] team / roles / cross_review / review_with): off by default (review_request
# refused, not among the tools of a sub-session), the roles in models_policy, session_spawn role -> the backend of its role and a
# badge (role in the list), review_request on demand (a one-shot reviewer session, role review, that edits nothing; its answer told
# to the session reviewed as [review by ...]), the rights of a sub-session (its own changes only), auto (a turn that changed the
# repository reviewed by itself; the fixes after a review not reviewed again; a turn without change not reviewed).
# Usage: tests/manager/team_review.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The team by roles and the cross review of the sessions."""
import json
import os
import subprocess
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("team-review", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", enabled=True)
GIT = ["git", "-c", "user.name=t", "-c", "user.email=t@t.t"]

def data(request: dict) -> dict:
    return c.ask(request).get("data") or {}

def refused(answer: dict) -> bool:
    return not answer.get("ok", True) or "error" in answer

def sub(owner: str, tool: str, **args: object) -> dict:
    return c.ask({"cmd": tool, "origin": "sub", "owner": owner, "tool": tool, **args})

def setting(key: str, value: str) -> None:
    c.ask({"cmd": "settings_set", "section": "policy", "key": key, "value": value})

def said() -> list:
    # the prompts the agents got (fake.log keeps them as JSON strings)
    return [json.loads(p) if p.startswith('"') else p for p in c.prompts()]

def reviews() -> list:
    return [p for p in said() if p.startswith("[cross review]")]

def told() -> list:
    return [p for p in said() if p.startswith("[review by ")]

def edit(name: str, text: str) -> None:
    with open(os.path.join(c.T, "work", name), "w", encoding="utf-8") as out:
        out.write(text)

try:
    os.makedirs(os.path.join(c.T, "work"), exist_ok=True)
    subprocess.run(GIT + ["init", "-q", os.path.join(c.T, "work")], check=True)
    edit("a.txt", "one\n")
    subprocess.run(GIT + ["-C", os.path.join(c.T, "work"), "add", "-A"], check=True)
    subprocess.run(GIT + ["-C", os.path.join(c.T, "work"), "commit", "-qm", "init"], check=True)
    c.start()
    worker = c.spawn("worker")
    policy = data({"cmd": "models_policy"})
    check("off by default: team, cross_review", policy.get("team") is False and policy.get("cross_review") == "off", str(policy)[:300])
    check("      review_request refused", refused(c.ask({"cmd": "review_request", "origin": "mcp", "session": worker})))
    check("      not a tool of a sub-session", "review_request" not in data({"cmd": "sub_tools", "origin": "sub", "owner": worker}).get("tools", []))

    setting("team", "true")
    setting("roles", "code=anthropic/sonnet, review=anthropic/haiku")
    setting("cross_review", "on_demand")
    policy = data({"cmd": "models_policy"})
    check("the roles in models_policy", policy.get("team") is True and policy.get("roles") == {"code": "anthropic/sonnet", "review": "anthropic/haiku"},
          str(policy.get("roles")))
    coder = c.spawn("coder", role="code")
    check("session_spawn role: the backend of its role, its badge", c.listed(coder).get("backend") == "anthropic/sonnet"
          and c.listed(coder).get("role") == "code", str(c.listed(coder))[:300])
    labelled = c.spawn("labelled", role="plan", backend="anthropic/haiku")
    check("      a backend given wins over its role", c.listed(labelled).get("backend") == "anthropic/haiku" and c.listed(labelled).get("role") == "plan")
    check("      a tool of a sub-session now", "review_request" in data({"cmd": "sub_tools", "origin": "sub", "owner": worker}).get("tools", []))

    edit("a.txt", "two\n")
    asked = sub(worker, "review_request", focus="a.txt")
    check("on demand: a task for its own changes", not refused(asked) and bool((asked.get("data") or {}).get("task")), str(asked)[:300])
    check("      a reviewer of the review role, its prompt", c.wait(lambda: bool(reviews()), 20) and "Do NOT edit" in reviews()[-1]
          and "a.txt" in reviews()[-1], str(reviews())[-400:])
    reviewer = next((s for s in c.ask({"cmd": "list"}).get("data") or [] if s.get("name") == "review-worker"), {})
    check("      one-shot, role review, on anthropic/haiku", not reviewer or (reviewer.get("role") == "review" and reviewer.get("backend") == "anthropic/haiku"),
          str(reviewer)[:300])
    check("      its answer told to the session reviewed", c.wait(lambda: bool(told()), 20) and told()[-1].startswith("[review by anthropic/haiku of your changes]"),
          str(said())[-400:])
    check("      the reviewer closed after", c.wait(lambda: not any(s.get("name") == "review-worker" for s in c.ask({"cmd": "list"}).get("data") or []), 20))
    check("a sub-session: another one's changes refused", refused(sub(worker, "review_request", session=coder)))
    check("the global session: any session", not refused(c.ask({"cmd": "review_request", "origin": "mcp", "session": coder})))
    c.wait(lambda: len(reviews()) >= 2, 20)

    setting("cross_review", "auto")
    auto = c.spawn("auto")
    count = len(reviews())
    c.ask({"cmd": "send", "session": auto, "text": "look only"})
    c.wait(lambda: False, 3)
    check("auto: a turn without change not reviewed", len(reviews()) == count, str(reviews())[-300:])
    edit("b.txt", "new\n")
    c.ask({"cmd": "send", "session": auto, "text": "write b"})
    check("      a turn that changed the repository reviewed", c.wait(lambda: len(reviews()) > count and "session auto" in reviews()[-1], 20), str(reviews())[-300:])
    count = len(reviews())
    edit("b.txt", "fixed\n")  # its fixes: the turn of the review told changes the repository
    check("      its answer told", c.wait(lambda: len(told()) >= 3, 20), str(said())[-300:])
    c.wait(lambda: False, 4)
    check("      the fixes after a review not reviewed again", len(reviews()) == count, str(reviews())[-300:])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
