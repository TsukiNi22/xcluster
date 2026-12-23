#!/usr/bin/env python3
# The sub-globals: a lead session per category (lead_spawn of the global session) - asked to the user ([global] leads = ask),
# one per category, max_leads at once, off refused -, its rights (the sessions of its category only: prompt, describe, tasks; the
# category stays its own), git push taken away from it and lead_push asked to the user with what goes out, its settings protected.
# Usage: tests/session/sub_global.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The sub-globals: lead_spawn, the rights of a lead, lead_push, the limits."""
import json
import subprocess
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("sub-global", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", enabled=True)
GIT = ["git", "-c", "user.name=t", "-c", "user.email=t@t.t"]

def data(request: dict) -> dict:
    return c.ask(request).get("data") or {}

def failed(request: dict) -> bool:
    answer = c.ask(request)
    return not answer.get("ok", True) or "error" in answer

answered: set = set()

def core_ask(session: str = "g") -> dict:
    # the question of the core not answered yet (one answered may still be listed a moment)
    perms = (data({"cmd": "status", "session": session}) or {}).get("permissions", [])
    return next((p for p in perms if p.get("request_id", "").startswith("core-") and p["request_id"] not in answered), {})

def answer(label: str, session: str = "g") -> None:
    ask = core_ask(session)
    answered.add(ask["request_id"])
    c.ask({"cmd": "allow", "session": session, "request_id": ask["request_id"], "answers": {ask["questions"][0]["question"]: label}})

def sub(owner: str, tool: str, cmd: str, **args: object) -> dict:
    return c.ask({"cmd": cmd, "origin": "sub", "owner": owner, "tool": tool, **args})

def refused(answer_: dict) -> bool:
    return not answer_.get("ok", True) or "error" in answer_

def leads() -> list:
    return [s for s in c.ask({"cmd": "list"}).get("data") or [] if s.get("lead")]

try:
    c.start()
    first, second, other = c.spawn("alpha"), c.spawn("beta"), c.spawn("gamma")
    for sid, category in ((first, "work"), (second, "work"), (other, "perso")):
        c.ask({"cmd": "describe", "session": sid, "category": category})

    asked = data({"cmd": "lead_spawn", "origin": "mcp", "category": "work", "reason": "two sessions on one release"})
    check("ask: the user asked first", "asked" in asked and c.wait(lambda: bool(core_ask()), 10), json.dumps(asked))
    preview = core_ask().get("questions", [{}])[0].get("options", [{}])[0].get("preview", "")
    check("      the category and its sessions beside Allow", "category work, 2 session(s)" in preview, preview)
    answer("Deny")
    check("      Deny: none started, the global session told", c.wait(lambda: any("refused a sub-global for work" in p for p in c.prompts()), 15)
          and not leads(), str(c.prompts())[-300:])
    data({"cmd": "lead_spawn", "origin": "mcp", "category": "work"})
    c.wait(lambda: bool(core_ask()), 10)
    answer("Allow")
    check("      Allow: the lead of work started", c.wait(lambda: len(leads()) == 1, 15) and leads()[0].get("category") == "work"
          and leads()[0].get("name") == "lead-work", json.dumps(leads()))
    lead = leads()[0].get("id", "") if leads() else ""
    check("      the global session told", c.wait(lambda: any("allowed the sub-global of work" in p for p in c.prompts()), 15), str(c.prompts())[-300:])
    again = data({"cmd": "lead_spawn", "origin": "mcp", "category": "work"})
    check("one per category: the one running given back", again.get("exists") is True and again.get("id") == lead and not core_ask(), json.dumps(again))

    def lead_argv() -> list:
        return next((json.loads(line[5:]) for line in c.log().splitlines() if line.startswith("ARGV ")
                     and "sub-global of the category `work`" in line), [])
    c.wait(lambda: bool(lead_argv()), 15)  # its agent may log its arguments a moment after it is listed (a loaded machine)
    argv = lead_argv()
    check("its agent: git push taken away, its MCP, its prompt", "Bash(git push:*)" in argv and "--mcp-config" in argv, json.dumps(argv)[:300])
    tools = set(data({"cmd": "sub_tools", "origin": "sub", "owner": lead}).get("tools", []))
    check("its tools: the sessions, lead_push", {"session_send", "session_list", "session_describe", "lead_push", "task_add"} <= tools, str(sorted(tools)))
    # (session_send / session_list: the cross-tree policy of this test gives them to every session; lead_push and the tree tools never)
    check("      a plain sub-session has none of them", not {"lead_push", "session_promote", "session_split"} & set(data({"cmd": "sub_tools", "origin": "sub", "owner": first}).get("tools", [])))

    listed = {s.get("id") for s in sub(lead, "session_list", "list").get("data") or []}
    check("session_list: its category only", first in listed and second in listed and other not in listed, str(listed))
    check("session_send: a session of its category", not refused(sub(lead, "session_send", "send", session=first, text="build the docs")))
    check("      another category refused", refused(sub(lead, "session_send", "send", session=other, text="x")))
    check("      the global session refused", refused(sub(lead, "session_send", "send", session="g", text="x")))
    check("session_describe: tags yes, its category stays", not refused(sub(lead, "session_describe", "describe", session=first, tags=["release"]))
          and refused(sub(lead, "session_describe", "describe", session=first, category="perso")))
    check("task_add: for its category only", not refused(sub(lead, "task_add", "task_add", prompt="check", target=second))
          and refused(sub(lead, "task_add", "task_add", prompt="check", target=other)))
    check("lead_push: never a plain sub-session's", refused(sub(first, "lead_push", "lead_push")))
    check("      never the global session's", failed({"cmd": "lead_push", "origin": "mcp"}))

    remote, repo = f"{c.T}/remote.git", f"{c.T}/work/repo"
    subprocess.run(["git", "init", "-q", "--bare", remote], check=True)
    subprocess.run(["git", "clone", "-q", remote, repo], check=True, stderr=subprocess.DEVNULL)
    with open(f"{repo}/a.txt", "w", encoding="utf-8") as out:
        out.write("a\n")
    subprocess.run(GIT + ["-C", repo, "add", "."], check=True)
    subprocess.run(GIT + ["-C", repo, "commit", "-qm", "feat: the first one"], check=True)
    subprocess.run(GIT + ["-C", repo, "push", "-q", "-u", "origin", "HEAD"], check=True, stderr=subprocess.DEVNULL)
    with open(f"{repo}/b.txt", "w", encoding="utf-8") as out:
        out.write("b\n")
    subprocess.run(GIT + ["-C", repo, "add", "."], check=True)
    subprocess.run(GIT + ["-C", repo, "commit", "-qm", "fix: going out"], check=True)
    pushed = lambda: "fix: going out" in subprocess.run(["git", "--git-dir", remote, "log", "--oneline", "--all"], capture_output=True, text=True).stdout
    asked = sub(lead, "lead_push", "lead_push", cwd=repo, reason="the release").get("data") or {}
    check("lead_push: the user asked", "asked" in asked and c.wait(lambda: bool(core_ask(lead)), 10), json.dumps(asked))
    preview = core_ask(lead).get("questions", [{}])[0].get("options", [{}])[0].get("preview", "")
    check("      what goes out beside Allow", "fix: going out" in preview and "feat: the first one" not in preview, preview)
    answer("Deny", lead)
    check("      Deny: nothing pushed, the lead told", c.wait(lambda: any("refused the push" in p for p in c.prompts()), 15) and not pushed())
    sub(lead, "lead_push", "lead_push", cwd=repo)
    c.wait(lambda: bool(core_ask(lead)), 10)
    answer("Allow", lead)
    check("      Allow: pushed, the lead told", c.wait(pushed, 20) and c.wait(lambda: any(": pushed." in p for p in c.prompts()), 15), str(c.prompts())[-300:])

    check("its settings protected from the global session", failed({"cmd": "settings_set", "origin": "mcp", "section": "global", "key": "leads", "value": "auto"}))
    c.ask({"cmd": "settings_set", "section": "global", "key": "max_leads", "value": "1"})
    c.ask({"cmd": "settings_set", "section": "global", "key": "leads", "value": "auto"})
    check("auto: no question, max_leads kept", c.wait(lambda: "max_leads" in json.dumps(c.ask({"cmd": "lead_spawn", "origin": "mcp", "category": "perso"})), 10)
          and not core_ask() and len(leads()) == 1)
    c.ask({"cmd": "settings_set", "section": "global", "key": "leads", "value": "off"})
    check("off: refused", c.wait(lambda: "leads = off" in json.dumps(c.ask({"cmd": "lead_spawn", "origin": "mcp", "category": "perso"})), 10))
    mcp = subprocess.run([fake_harness.BIN, "mcp"], env=c.env, input=json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/list"}) + "\n",
                         capture_output=True, text=True, timeout=30, cwd=c.T)
    names = {t.get("name") for t in json.loads(mcp.stdout.splitlines()[0]).get("result", {}).get("tools", [])} if mcp.stdout else set()
    check("the global session: lead_spawn, never lead_push", "lead_spawn" in names and "lead_push" not in names, str(len(names)))
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
