#!/usr/bin/env python3
# The places of the sessions changed (session_promote / demote / split / reparent / request_split): by the parent or the global of the
# tree (or you), checked (the primary global never moved, a kind against the rules refused, no cycle, [global] max_leads), done at once when
# the session is idle and at the end of its turn when it works, the sessions moved told (a hidden note with their next prompt), the split
# parts sub-sessions of the one split (made a sub-global), a sub-session asking its parent; [agent] orchestration ultra: done, hybrid: the
# user asked first; the CLI (xcluster tree ...); the tools of each kind.
# Usage: tests/session/session_tree_change.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The session trees: promote, demote, split, reparent."""
import subprocess
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check, BIN

CONFIG = ('[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n[agent]\norchestration = "ultra"\nsub_spawn = true\n'
          '[global]\nleads = "auto"\nmax_leads = 3\n[sessions]\nsession_policy = "parent-child"\n')
c = Core("session-tree-change", CONFIG, "fake_claude.py", env={"FAKE_CLAUDE_DELAY": "4"}, enabled=True)
work = f"{c.T}/work"

def spawn(name: str, **more: object) -> str:
    """A session made by the global session (its MCP): its child, unless told."""
    return (c.ask({"cmd": "spawn", "cwd": work, "name": name, "origin": "mcp", **more}).get("data") or {}).get("id", "")

def move(cmd: str, session: str, by: str = "g", **more: object) -> dict:
    """A change of place asked by a session (g: its MCP; another one: the MCP of a sub-session)."""
    if by == "g":
        return c.ask({"cmd": cmd, "session": session, "origin": "mcp", "tool": f"session_{cmd}", **more})
    return c.ask({"cmd": cmd, "session": session, "origin": "sub", "owner": by, "tool": f"session_{cmd}", **more})

def place(sid: str) -> tuple:
    s = c.listed(sid)
    return s.get("kind"), s.get("parent")

def refused(answer: dict, words: str) -> bool:
    return not answer.get("ok", True) and words in answer.get("error", "")

def told(sid: str, words: str) -> bool:
    """Its next prompt carries the note (hidden): sent one, the fake agent saw it."""
    c.ask({"cmd": "send", "session": sid, "text": f"go on {sid}"})
    return c.wait(lambda: any(words in p and f"go on {sid}" in p for p in c.prompts()), 15)

def core_ask(session: str = "g") -> dict:
    perms = (c.ask({"cmd": "status", "session": session}).get("data") or {}).get("permissions", [])
    return next((p for p in perms if p.get("request_id", "").startswith("core-")), {})

try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 20)
    # g > lead (sub-global) > w1, w2; g > w3
    lead = spawn("lead", kind="sub-global")
    w1 = spawn("w1", parent=lead)
    w2 = spawn("w2", parent=lead)
    w3 = spawn("w3")
    c.wait(lambda: all(c.listed(s).get("state") == "idle" for s in (lead, w1, w2, w3)), 20)
    check("the tree", (place(lead), place(w1), place(w3)) == (("sub-global", "g"), ("sub-session", lead), ("sub-session", "g")))

    # the tools of each kind
    tools = (c.ask({"cmd": "sub_tools", "origin": "sub", "owner": w1}).get("data") or {}).get("tools", [])
    check("tools: a sub-session asks a split, moves nobody", "session_request_split" in tools and "session_split" not in tools, str(tools))
    tools = (c.ask({"cmd": "sub_tools", "origin": "sub", "owner": lead}).get("data") or {}).get("tools", [])
    check("       a sub-global moves the sessions under it", all(t in tools for t in ("session_promote", "session_demote", "session_split", "session_reparent")), str(tools))

    # promote / demote (ultra: done at once, idle)
    done = move("promote", w3)
    check("promote: done now (idle)", (done.get("data") or {}).get("when") == "now" and place(w3) == ("sub-global", "g"), str(done) + str(place(w3)))
    check("         told with its next prompt", told(w3, "you were promoted from a sub-session to a sub-global"))
    tools = (c.ask({"cmd": "sub_tools", "origin": "sub", "owner": w3}).get("data") or {}).get("tools", [])
    check("         its tools follow", "session_split" in tools, str(tools))
    check("         again: refused", refused(move("promote", w3), "a sub-session only"))
    check("         the global itself: refused", refused(move("promote", "g"), "keeps its place"))
    check("         by a sibling: refused", refused(move("promote", w2, by=w1), "off for the sub-sessions"))
    sub = spawn("w3-child", parent=w3)
    check("         it has children now", place(sub) == ("sub-session", w3), str(place(sub)))
    check("demote: a sub-session refused", refused(move("demote", sub), "a sub-global only"))
    done = move("demote", w3)
    check("demote: its children to its parent", c.wait(lambda: place(w3) == ("sub-session", "g") and place(sub) == ("sub-session", "g"), 15), str(done) + str(place(sub)))
    check("        the child moved is told", told(sub, "was demoted: you are now under"))

    # reparent: under a sub-global, a cycle refused, out of the trees
    done = move("reparent", w3, parent=lead)
    check("reparent: under the lead", c.wait(lambda: place(w3) == ("sub-session", lead), 15), str(done))
    check("          under a sub-session: refused", refused(move("reparent", w3, parent=w1), "only a global or a sub-global has children"))
    done = move("reparent", sub, parent="")
    check("          no parent: an annex", c.wait(lambda: place(sub) == ("annex", ""), 15), str(done) + str(place(sub)))
    split = move("split", sub, parts=[{"name": "p", "prompt": "x"}])
    check("          an annex: never split", refused(split, "outside every tree"), str(split))
    check("          the lead moves its own only", refused(move("reparent", w3, by=lead, parent="g"), "not under you"))

    # split: the session a sub-global, its parts tasks starting sub-sessions under it
    done = move("split", w2, parts=[{"name": "part-a", "prompt": "take the parser"}, {"name": "part-b", "prompt": "take the tests"}])
    check("split: done", (done.get("data") or {}).get("kind") == "sub-global" and len((done.get("data") or {}).get("tasks", [])) == 2, str(done))
    parts = lambda: [s for s in c.ask({"cmd": "list"}).get("data") or [] if s.get("name") in ("part-a", "part-b")]
    c.wait(lambda: len(parts()) == 2, 30)
    check("       its parts under it", sorted((s.get("kind"), s.get("parent")) for s in parts()) == [("sub-session", w2)] * 2, str(parts()))
    check("       a part without a prompt: refused", refused(move("split", w1, parts=[{"name": "p"}]), "a name and a prompt"))
    check("reparent: under its own child: refused", refused(move("reparent", lead, parent=w2), "never put under itself"))

    # max_leads: lead, w2 + one more at most
    check("max_leads: the 3rd sub-global", move("promote", w1).get("ok", False))
    check("           a 4th refused", refused(move("promote", w3), "max_leads"))
    move("demote", w1)
    c.wait(lambda: place(w1)[0] == "sub-session", 15)

    # a sub-session asks its parent
    asked = c.ask({"cmd": "request_split", "origin": "sub", "owner": w3, "tool": "session_request_split", "reason": "the refactor is too big"})
    check("request_split: its parent asked", asked.get("ok", False) and c.wait(lambda: any("[split asked by w3" in p for p in c.prompts()), 15), str(asked))
    check("               by a sub-global: refused", refused(c.ask({"cmd": "request_split", "origin": "sub", "owner": lead, "tool": "session_request_split",
          "reason": "x"}), "off for the sub-sessions"))

    # during a turn: at its end
    c.ask({"cmd": "send", "session": w1, "text": "slow"})
    c.wait(lambda: c.listed(w1).get("state") == "working", 10)
    done = move("promote", w1, by=lead)
    check("busy: at the end of its turn", (done.get("data") or {}).get("when") == "end of turn" and place(w1)[0] == "sub-session", str(done))
    check("      done once it ended", c.wait(lambda: place(w1)[0] == "sub-global", 20), str(place(w1)))

    # hybrid: the user decides first
    c.ask({"cmd": "settings_set", "section": "agent", "key": "orchestration", "value": "hybrid"})
    done = move("demote", w1, by=lead)
    check("hybrid: asked to the user", "asked" in (done.get("data") or {}) and place(w1)[0] == "sub-global", str(done))
    ask = {}
    c.wait(lambda: bool(core_ask(lead)), 10)
    ask = core_ask(lead)
    check("        a question in the lead", bool(ask), str(ask))
    if ask:
        c.ask({"cmd": "allow", "session": lead, "request_id": ask["request_id"], "answers": {ask["questions"][0]["question"]: "Allow"}})
        check("        done on Allow", c.wait(lambda: place(w1)[0] == "sub-session", 15), str(place(w1)))
    done = c.ask({"cmd": "promote", "session": w1})
    check("        you: never asked", (done.get("data") or {}).get("when") == "now", str(done))

    # the CLI
    run = subprocess.run([BIN, "tree", "demote", w1], env=c.env, capture_output=True, text=True, timeout=30, check=False)
    check("CLI: tree demote", run.returncode == 0 and place(w1)[0] == "sub-session", run.stdout + run.stderr)
finally:
    c.stop()
    c.clean()
fake_harness.finish()
