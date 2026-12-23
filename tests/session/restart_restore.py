#!/usr/bin/env python3
# The main instance after a restart: its core stopped under it (an update, a reboot, a logout, Restart, a crash) comes back with its sessions
# and its global session by itself, as an independent instance does (serve --restore); only a quit of the user (its quit key, its close
# button: the detach of its last interface with quit) asks the previous-run question at the next start.
# Usage: tests/session/restart_restore.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The sessions of the main instance restored after a stop that was not a quit of the user."""
import json
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

CONFIG = '[ui]\nnotify = false\nmachine_days = 0\nrestore = "ask"\n[commands]\nclaude = "{AGENT}"\n'

def saved() -> dict:
    with open(f"{c.T}/data/state.json", encoding="utf-8") as state:
        return json.load(state)

c = Core("restart-restore", CONFIG, "fake_claude.py", enabled=True)
try:
    # ---- a stop under it (SIGTERM: a reboot, a logout, Restart): back by itself
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 15)
    sid = c.spawn("worker")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 15)
    code = c.stop()
    check("the first run stops, not as a quit of the user", code == 0 and saved().get("quit") is False, json.dumps(saved().get("quit")))
    c.start("--linger")  # the core of the interfaces of the main instance (an interface starts it)
    c.interface()
    state = c.sync()
    check("no previous-run question", state.get("restore_ask") is False, json.dumps(state.get("restore_ask")))
    check("its session restored by itself", c.wait(lambda: c.listed(sid).get("state") == "idle", 20), json.dumps(c.listed(sid))[:200])
    check("its global session back", c.wait(lambda: c.listed("g").get("state") == "idle", 20), json.dumps(c.listed("g"))[:200])

    # ---- its last interface quit by the user: the core stops (linger), the next start asks
    c.synced = False
    time.sleep(0.5)
    c.ask({"cmd": "detach", "client": "test:1", "quit": True})
    check("the core stops with its last interface", c.wait(lambda: c.core is not None and c.core.poll() is not None, 20), "still running")
    c.stop()
    check("the run marked as quit by the user", saved().get("quit") is True, json.dumps(saved().get("quit")))
    c.start("--linger")
    c.interface()
    state = c.sync()
    check("after a quit of the user: the previous-run question", state.get("restore_ask") is True, json.dumps(state.get("restore_ask")))
    got = c.ask({"cmd": "restore_answer", "restore": True}, 30)
    check("answered: its session back", got.get("ok") is True and c.wait(lambda: c.listed(sid).get("state") == "idle", 20), json.dumps(got)[:200])
    check("a new run: no longer marked as quit", c.wait(lambda: saved().get("quit") is False, 10), json.dumps(saved().get("quit")))

    # ---- its token figures over a restart: the split by kind kept (the cache read never counted as input)
    c.synced = False
    c.stop()
    split = {"input": 10, "output": 5, "cache_read": 80, "cache_write": 5, "cache_write_1h": 0, "thinking": 0, "turns": 7, "unsplit": 0}
    state = saved()
    for spec in state["sessions"]:
        if spec.get("id") == sid:
            spec["tokens"] = 100
            spec["usage"] = split
    with open(f"{c.T}/data/state.json", "w", encoding="utf-8") as out:
        json.dump(state, out)
    c.start("--linger")
    c.interface()
    c.sync()
    check("its session back again", c.wait(lambda: c.listed(sid).get("state") == "idle", 20), json.dumps(c.listed(sid))[:200])
    c.synced = False
    c.stop()
    kept = next((spec for spec in saved()["sessions"] if spec.get("id") == sid), {})
    check("its total still split by kind, its turns kept", kept.get("usage") == split and kept.get("tokens") == 100, json.dumps(kept.get("usage")))
finally:
    c.clean()
fake_harness.finish()
