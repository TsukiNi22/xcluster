#!/usr/bin/env python3
# The session policy in the core ([sessions] session_policy, annex_to_global): what a session may do to the other ones through its MCP tools
# and the xcluster CLI run in its shell (CLUSTER_RUN_SESSION); you are never limited. parent-child (the default): a parent on its own
# children, a child writes to its parent; parent-child-strict: a child answers its parent only (a message received); siblings: the same
# depth of the same tree; all-levels: the whole tree; cross-tree: everything. An annex reaches none / the globals / the sub-globals too.
# The refusal names the policy; the setting annex_to_global greyed with cross-tree.
# Usage: tests/session/session_policy.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The session policy: who may act on whom."""
import subprocess
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check, BIN

CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n[sessions]\nsession_policy = "parent-child"\n'
c = Core("session-policy", CONFIG, "fake_claude.py", enabled=True)
work = f"{c.T}/work"

def spawn(name: str, **more: str) -> str:
    """A session made by the global session (its MCP): its child, unless told."""
    return (c.ask({"cmd": "spawn", "cwd": work, "name": name, "origin": "mcp", **more}).get("data") or {}).get("id", "")

def as_cli(caller: str, *args: str) -> subprocess.CompletedProcess:
    """The xcluster CLI as the tools of a session run it."""
    return subprocess.run([BIN, *args], env={**c.env, "CLUSTER_RUN_SESSION": caller}, capture_output=True, text=True, timeout=30, check=False)

def send(caller: str, target: str) -> tuple:
    """caller writes to target with the CLI of its shell: (allowed, what was said)."""
    run = as_cli(caller, "send", target, f"hello from {caller}")
    return run.returncode == 0, (run.stdout + run.stderr).strip()

def policy(value: str, reach: str = "none") -> None:
    for key, v in (("session_policy", value), ("annex_to_global", reach)):
        answer = c.ask({"cmd": "settings_set", "section": "sessions", "key": key, "value": v})
        check(f"set {key} = {v}", answer.get("ok", False), str(answer))

try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 20)
    # g > lead (sub-global) > w1, w2; g > w3; an annex made in an interface
    lead = spawn("lead", kind="sub-global")
    w1 = spawn("w1", parent=lead)
    w2 = spawn("w2", parent=lead)
    w3 = spawn("w3")
    annex = (c.ask({"cmd": "spawn", "cwd": work, "name": "annex"}).get("data") or {}).get("id", "")
    c.wait(lambda: all(c.listed(s).get("state") == "idle" for s in (lead, w1, w2, w3, annex)), 20)
    check("the tree", (c.listed(lead).get("kind"), c.listed(w1).get("parent"), c.listed(w3).get("parent"), c.listed(annex).get("kind"))
          == ("sub-global", lead, "g", "annex"), str([c.listed(s) for s in (lead, w1, w3, annex)]))

    # parent-child (the default)
    ok, said = send("g", lead)
    check("parent-child: g writes to its child", ok, said)
    ok, said = send("g", w1)
    check("              not to a grandchild, the policy named", not ok and "parent-child" in said and "session_policy" in said, said)
    mcp = c.ask({"cmd": "send", "session": w1, "text": "x", "origin": "mcp"})
    check("              the same through its MCP tools", not mcp.get("ok", True) and "parent-child" in mcp.get("error", ""), str(mcp))
    ok, said = send(lead, w2)
    check("              a sub-global to its child", ok, said)
    ok, said = send(w1, w2)
    check("              a sibling: no", not ok and "parent-child" in said, said)
    ok, said = send(w1, lead)
    check("              a child writes to its parent", ok, said)
    closed = as_cli(w1, "close", lead)
    check("              but never acts on it", closed.returncode != 0 and "parent-child" in closed.stderr, closed.stderr)
    ok, said = send(annex, "g")
    check("              an annex: nobody", not ok and "annex_to_global" in said, said)
    ok, said = send("g", annex)
    check("              nor anyone on it", not ok and "annex" in said, said)
    you = c.ask({"cmd": "send", "session": w1, "text": "from you"})
    check("              you: everything", you.get("ok", False), str(you))
    tools = c.ask({"cmd": "sub_tools", "origin": "sub", "owner": w1}).get("data") or {}
    check("              a sub-session: no tool to reach its siblings", "session_send" not in tools.get("tools", []), str(tools.get("tools")))

    # parent-child-strict: a child answers, never writes first
    policy("parent-child-strict")
    ok, said = send(w1, lead)
    check("strict: a child never writes first", not ok and "parent-child-strict" in said, said)
    ok, said = send(lead, w1)
    check("        its parent writes to it", ok, said)
    ok, said = send(w1, lead)
    check("        then it answers, once", ok, said)
    ok, said = send(w1, lead)
    check("        not twice", not ok, said)

    # siblings: the same depth of the same tree (cousins too)
    policy("siblings")
    ok, said = send(w1, w2)
    check("siblings: w1 -> w2", ok, said)
    ok, said = send(w3, lead)
    check("          same depth, another parent", ok, said)
    ok, said = send("g", w1)
    check("          still not a grandchild", not ok and "siblings" in said, said)
    tools = c.ask({"cmd": "sub_tools", "origin": "sub", "owner": w1}).get("data") or {}
    check("          a sub-session gets the tools to reach them", "session_send" in tools.get("tools", []), str(tools.get("tools")))

    # all-levels, the annex reach
    policy("all-levels", "globals")
    ok, said = send("g", w1)
    check("all-levels: g -> a grandchild", ok, said)
    ok, said = send(w1, "g")
    check("            w1 -> g", ok, said)
    ok, said = send(annex, "g")
    check("annex_to_global globals: an annex -> g", ok, said)
    ok, said = send(annex, lead)
    check("                         not a sub-global", not ok, said)
    policy("all-levels", "sub-globals")
    ok, said = send(annex, lead)
    check("annex_to_global sub-globals: an annex -> a sub-global", ok, said)
    ok, said = send(annex, w1)
    check("                             never a sub-session", not ok, said)

    # cross-tree: everything; annex_to_global then has no effect (greyed)
    policy("cross-tree")
    ok, said = send(annex, w1)
    check("cross-tree: everything", ok and send("g", annex)[0], said)
    settings = c.ask({"cmd": "settings_get"}).get("data") or []
    greyed = next((s.get("greyed", "") for s in settings if s.get("section") == "sessions" and s.get("key") == "annex_to_global"), None)
    check("            annex_to_global greyed, told why", greyed == "already allowed by policy: cross-tree", str(greyed))
    policy("parent-child")
    settings = c.ask({"cmd": "settings_get"}).get("data") or []
    greyed = next((s.get("greyed", "") for s in settings if s.get("section") == "sessions" and s.get("key") == "annex_to_global"), None)
    check("            not greyed with another policy", greyed == "", str(greyed))
    # a caller of another instance (its shell's variable left over): the user
    ok, said = send("s999", w1)
    check("an unknown caller: you", ok, said)
finally:
    c.stop()
    c.clean()
fake_harness.finish()
