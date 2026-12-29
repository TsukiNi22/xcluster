#!/usr/bin/env python3
# An update neither waits for background work nor cuts it: the new version is run in the same process and takes the agents back (same processes, their
# background shell, Monitor and sub-agent alive, a line half written read whole, a prompt queued given once, a permission and a question still answered).
# A new binary that can't start: this version goes on, its agents with it.
# Usage: tests/app/update_live.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The agents handed over an update."""
import json
import os
import shutil
import stat
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import BIN, Core, check

# no description made by a one-shot agent: every agent of the log is the one of a session, kept by the update
CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[sessions]\ndescribe = "off"\n[commands]\nclaude = "{AGENT}"\n'

def newer(c: Core, copy: str) -> None:
    # a newer version installed: a script answering 99.0.0, the same binary behind it
    real = f"{c.T}/bin/real"
    shutil.copy(BIN, real)
    os.chmod(real, os.stat(real).st_mode | stat.S_IEXEC)
    with open(f"{copy}.new", "w", encoding="utf-8") as script:
        script.write(f'#!/bin/sh\nif [ "$1" = "--version" ]; then echo "xcluster 99.0.0"; exit 0; fi\nif [ "$1" = "--notes" ]; then exit 0; fi\nexec {real} "$@"\n')
    os.chmod(f"{copy}.new", 0o755)
    os.rename(f"{copy}.new", copy)

def alive(pid: int) -> bool:
    try:
        with open(f"/proc/{pid}/stat", encoding="utf-8") as out:
            return out.read().rsplit(")", 1)[1].split()[0] != "Z"
    except OSError:
        return False

def descriptors(pid: int) -> dict:
    found = {}
    for number in os.listdir(f"/proc/{pid}/fd"):
        try:
            found[int(number)] = os.readlink(f"/proc/{pid}/fd/{number}")
        except OSError:
            pass  # closed meanwhile
    return found

def logged(c: Core, word: str) -> list:
    return [line.split(" ", 1)[1] for line in c.log().splitlines() if line.startswith(word + " ")]

def agents(c: Core, sid: str) -> list:
    return sorted(a.get("taskId", a.get("task_id", "")) for a in c.ask({"cmd": "agents", "session": sid}).get("data") or [] if a.get("status") == "running")

def hello(c: Core) -> dict:
    try:
        return c.ask({"cmd": "hello"}, 5).get("data") or {}
    except (OSError, ValueError):
        return {}

def run(name: str, env: dict, fails: bool) -> None:
    c = Core(name, CONFIG, "fake_claude_live.py", env=env)
    said = " (the new binary does not start)" if fails else ""
    try:
        os.makedirs(f"{c.T}/bin")
        copy = f"{c.T}/bin/xcluster"
        shutil.copy(BIN, copy)
        os.chmod(copy, os.stat(copy).st_mode | stat.S_IEXEC)
        c.start("--no-global", "--linger", binary=copy)
        c.interface()
        worker = c.spawn("worker", "live work")
        guarded = c.spawn("guarded", "live perm")
        asker = c.spawn("asker", "hello")
        check("work under way" + said, c.wait(lambda: "HALF" in c.log() and len(agents(c, worker)) == 3, 20), str(agents(c, worker)) + c.log()[-400:])
        check("a permission asked" + said, c.wait(lambda: c.listed(guarded).get("state") == "permission", 15), str(c.listed(guarded))[:300])
        check("the third one idle" + said, c.wait(lambda: c.listed(asker).get("state") == "idle", 15), str(c.listed(asker))[:300])
        opened = c.ask({"cmd": "question_ask", "origin": "sub", "tool": "ask", "owner": asker, "questions": [{"question": "Go on?", "header": "Q", "options": [{"label": "Yes"}, {"label": "No"}]}]})
        question = (opened.get("data") or {}).get("id", "")
        check("a question of a session open" + said, question != "", json.dumps(opened)[:300])
        c.ask({"cmd": "send", "session": worker, "text": "PROMPT-QUEUED"})
        core = hello(c).get("pid")
        started = sorted(logged(c, "PID"))
        children = [int(p) for p in logged(c, "CHILD")]
        time.sleep(1)
        fds = descriptors(core)

        newer(c, copy)
        c.wait(lambda: hello(c).get("offered") == "99.0.0", 20)
        got = c.ask({"cmd": "upgrade", "action": "update"})
        check("the update asked" + said, got.get("ok") is True, json.dumps(got)[:200])

        def switched() -> bool:
            now = hello(c)
            return now.get("pid") == core and now.get("upgrading") is False and (fails or now.get("offered") != "99.0.0")

        # running turns and their background: not waited for
        check("switched at once, nothing waited for" + said, c.wait(switched, 30, 0.3), json.dumps(hello(c))[:300])
        time.sleep(2)
        if fails:
            with open(f"{c.T}/core.err", encoding="utf-8", errors="replace") as err:
                check("the failure told" + said, "the update failed" in err.read())
        check("the same agents, none started again" + said, sorted(logged(c, "PID")) == started and all(alive(int(p)) for p in started), f"{started} {logged(c, 'PID')}")
        check("the background shell alive" + said, bool(children) and all(alive(p) for p in children), str(children))
        check("the shell, the Monitor and the sub-agent still shown" + said, c.wait(lambda: agents(c, worker) == ["live-agent", "live-monitor", "live-shell"], 10), str(agents(c, worker)))
        check("the turn goes on" + said, c.listed(worker).get("state") == "working", json.dumps({k: c.listed(worker).get(k) for k in ("state", "queued", "step", "last_error", "warning")}))
        # one open for a request under way closes by itself, a lost one stays: the count given the time to come down
        c.wait(lambda: len(descriptors(core)) <= len(fds) + 3, 30, 0.3)
        after = descriptors(core)
        check("no descriptor lost on the way" + said, len(after) <= len(fds) + 3, f"{len(fds)} -> {len(after)}\nbefore {sorted(fds.items())}\nafter {sorted(after.items())}")

        c.ask({"cmd": "allow", "session": guarded, "request_id": ((c.listed(guarded).get("permissions") or [{}])[0]).get("request_id", "perm-live")})
        check("the permission answered, its agent told" + said, c.wait(lambda: any("perm-live" in a for a in logged(c, "ANSWERED")), 15), c.log()[-500:])
        def asked() -> dict:
            return c.ask({"cmd": "question_wait", "origin": "sub", "tool": "ask", "owner": asker, "id": question, "seconds": 1}).get("data") or {}

        def answered() -> bool:
            state = asked()
            return state.get("done") is True and "Yes" in json.dumps(state.get("answers", {}))

        check("the question still open for its call" + said, asked().get("done") is False)  # a call asks every 2 s: it goes on with the new version
        c.ask({"cmd": "allow", "session": asker, "request_id": question, "answers": {"Go on?": "Yes"}})

        check("the question answered, its call gets it" + said, c.wait(answered, 15))
        open(f"{c.T}/go", "w", encoding="utf-8").close()
        check("the line written across it read whole" + said, c.wait(lambda: c.session_log(worker).count("SPLIT-LINE written across the update") == 1, 15),
              c.session_log(worker)[-500:])
        check("the prompt queued given once, at the end of the turn" + said,
              c.wait(lambda: sum("PROMPT-QUEUED" in line for line in logged(c, "PROMPT")) == 1 and c.listed(worker).get("state") == "idle", 15), c.log()[-500:])
        c.ask({"cmd": "send", "session": worker, "text": "PROMPT-AFTER"})
        check("a new prompt reaches the same agent" + said, c.wait(lambda: any("PROMPT-AFTER" in line for line in logged(c, "PROMPT")), 15)
              and sorted(logged(c, "PID")) == started, c.log()[-500:])
        check("nothing left of the hand-over" + said, not os.path.exists(f"{c.T}/data/handover.json"))
    finally:
        c.clean()

run("update-live", {}, False)
run("update-live-fail", {"XCLUSTER_TEST": "1", "XCLUSTER_TEST_EXEC_FAILS": "1"}, True)
fake_harness.finish()
