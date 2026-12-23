#!/usr/bin/env python3
# The session trees in the core: a state.json written before 3.0.0 placed at the start (the global, a lead under it as a sub-global, a
# session spawned by the lead its child, the others sub-sessions of g), kept on a restart; a spawn placed under the one that asks (the
# xcluster CLI run in a session's shell: CLUSTER_RUN_SESSION), an interface's spawn an annex, a sub-session's own spawn under its
# parent; the children of a closed sub-global go to its parent.
# Usage: tests/session/session_tree_state.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The session trees: migration and placement."""
import json
import subprocess
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check, BIN

CONFIG = '[ui]\nnotify = false\nmachine_days = 0\nrestore = "always"\n[commands]\nclaude = "{AGENT}"\n[sessions]\nsession_policy = "parent-child"\n'
c = Core("session-tree", CONFIG, "fake_claude.py", enabled=True)
work = f"{c.T}/work"

def old(sid: str, name: str, **more: object) -> dict:
    """A session as a version before 3.0.0 wrote it (no kind, no parent)."""
    return {"id": sid, "name": name, "cwd": work, "backend": "claude", "created": 1, **more}

state = {"version": 1, "next": 10, "sessions": [old("s1", "lead-web", lead="web", category="web"), old("s2", "plain"), old("s3", "by-lead"), old("s4", "by-plain")],
         "tasks": [{"id": "t1", "prompt": "x", "status": "done", "session": "s3", "by": "s1", "spawned": True},
                   {"id": "t2", "prompt": "y", "status": "done", "session": "s4", "by": "s2", "spawned": True}]}
with open(f"{c.T}/data/state.json", "w", encoding="utf-8") as out:
    json.dump(state, out)

def place(sid: str) -> tuple:
    s = c.listed(sid)
    return (s.get("kind", ""), s.get("parent", ""))

def cli(caller: str, *args: str) -> subprocess.CompletedProcess:
    """The xcluster CLI as the tools of a session run it (its shell: CLUSTER_RUN_SESSION)."""
    return subprocess.run([BIN, *args], env={**c.env, "CLUSTER_RUN_SESSION": caller}, capture_output=True, text=True, timeout=30, check=False)

try:
    c.start()
    c.wait(lambda: c.listed("s4") != {} and c.listed("g") != {}, 20)
    check("migration: g a global", place("g") == ("global", ""), str(place("g")))
    check("           the lead a sub-global of g", place("s1") == ("sub-global", "g"), str(place("s1")))
    check("           a session a sub-session of g", place("s2") == ("sub-session", "g"), str(place("s2")))
    check("           spawned by the lead: its child", place("s3") == ("sub-session", "s1"), str(place("s3")))
    check("           spawned by a sub-session: under its parent", place("s4") == ("sub-session", "g"), str(place("s4")))
    saved = json.load(open(f"{c.T}/data/state.json", encoding="utf-8"))
    c.ask({"cmd": "rename", "session": "s2", "name": "plain"})   # a save
    c.wait(lambda: any(s.get("kind") for s in json.load(open(f"{c.T}/data/state.json", encoding="utf-8")).get("sessions", [])), 10)
    saved = {s["id"]: (s.get("kind"), s.get("parent")) for s in json.load(open(f"{c.T}/data/state.json", encoding="utf-8")).get("sessions", [])}
    check("           written to state.json", saved.get("s3") == ("sub-session", "s1"), str(saved))

    # a spawn: from an interface an annex, asked a sub-session of a sub-global, a kind against the rules refused
    a = c.spawn("from-ui")
    check("spawn: from an interface, an annex", place(a) == ("annex", ""), str(place(a)))
    w = c.spawn("under-lead", parent="s1")
    check("       a parent told: its sub-session", place(w) == ("sub-session", "s1"), str(place(w)))
    bad = c.ask({"cmd": "spawn", "cwd": work, "name": "bad", "kind": "sub-global", "parent": "s2"})
    check("       under a sub-session as a sub-global: refused", not bad.get("ok", True) and "only a global or a sub-global has children" in bad.get("error", ""), str(bad))
    sub = c.ask({"cmd": "spawn", "cwd": work, "name": "by-sub", "origin": "cli", "caller": w})
    sid = (sub.get("data") or {}).get("id", "")
    check("       by a sub-session (its shell): under its parent", sid and place(sid) == ("sub-session", "s1"), str(sub) + str(place(sid)))

    # the CLI in a session's shell: as that session
    run = cli("s1", "spawn", work, "--name", "by-cli")
    made = next((s for s in c.ask({"cmd": "list"}).get("data") or [] if s.get("name") == "by-cli"), {})
    check("CLI in the shell of the lead: its child", made.get("kind") == "sub-session" and made.get("parent") == "s1", run.stdout + run.stderr + str(made))

    # the lead closed: its children to g
    c.ask({"cmd": "close", "session": "s1"})
    c.wait(lambda: place("s3")[1] == "g", 10)
    check("close: the children of a sub-global go to its parent", place("s3") == ("sub-session", "g") and place(w) == ("sub-session", "g"), f"{place('s3')} {place(w)}")
    restored = c.ask({"cmd": "restore", "session": "s1"})
    check("      restored: its place again", place("s1") == ("sub-global", "g"), str(restored) + str(place("s1")))

    # a restart: every place kept
    before = {s["id"]: (s.get("kind"), s.get("parent")) for s in c.ask({"cmd": "list"}).get("data") or []}
    c.stop()
    c.start()
    c.wait(lambda: c.listed("s3") != {}, 20)
    after = {s["id"]: (s.get("kind"), s.get("parent")) for s in c.ask({"cmd": "list"}).get("data") or []}
    check("restart: the places kept", all(after.get(k) == v for k, v in before.items()), f"{before} {after}")
finally:
    c.stop()
    c.clean()
fake_harness.finish()
