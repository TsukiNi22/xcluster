#!/usr/bin/env python3
# Improve the prompt: a one-shot model rewrites it, nothing is ever sent; code, mentions, files and a leading command come back as
# they were, the original is kept (revert), a doubt is asked in a question popup, a rewrite losing a kept part replaces nothing.
# Usage: tests/agent/improve.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Improve the prompt: rewritten, never sent."""
import fcntl
import json
import os
import pty
import select
import signal
import struct
import termios
import time

import pyte

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import BIN, Core, check

c = Core("improve", '[ui]\nnotify = false\nmachine_days = 0\n[agent]\nrtk_hook = false\n[commands]\nclaude = "{AGENT}"\n', "fake_oneshot.py",
         {"FAKE_ONESHOT_SESSION": "fake_claude.py"}, enabled=True)
c.env["FAKE_ONESHOT_LOG"] = f"{c.T}/oneshot.log"

def calls() -> list:
    try:
        with open(f"{c.T}/oneshot.log", encoding="utf-8") as out:
            return [x for x in map(json.loads, out) if any(a.startswith("You rewrite a prompt") for a in x["args"])]
    except OSError:
        return []

def job(jid: str) -> dict:
    return c.ask({"cmd": "improve", "action": "state", "id": jid}).get("data") or {}

def improve(text: str, **more: object) -> dict:
    started = c.ask({"cmd": "improve", "action": "start", "text": text, **more})
    jid = (started.get("data") or {}).get("id", "")
    if not jid:
        return {"state": "refused", "note": json.dumps(started)}
    c.wait(lambda: job(jid).get("state") in ("done", "failed", "asking"), 20)
    return job(jid)

def pending(sid: str) -> list:
    return c.listed(sid).get("permissions") or []

try:
    c.start()
    sid = c.spawn("worker", "hello there")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20)
    before = c.prompts()

    text = "fix teh bug of `foo()` in src/main.cpp:12 like ::worker said, see #core\n```py\nx  =  1\n```"
    done = improve(text, session=sid)
    check("rewritten", done.get("state") == "done" and done.get("after", "").startswith("Better: "), json.dumps(done))
    check("     the original kept as written", done.get("before") == text, json.dumps(done))
    check("     code, mentions, files: identical", all(part in done.get("after", "") for part in
          ("`foo()`", "src/main.cpp:12", "::worker", "#core", "```py\nx  =  1\n```")), done.get("after", ""))
    asked = calls()[-1] if calls() else {"args": [], "stdin": ""}
    check("     the kept parts never given to the model", "foo()" not in asked["stdin"].split("<<<PROMPT")[-1] and "x  =  1" not in asked["stdin"].split("<<<PROMPT")[-1],
          asked["stdin"][-600:])
    check("     the end of the conversation told", "hello there" in asked["stdin"].split("<<<PROMPT")[0], asked["stdin"][:600])
    args = asked["args"]
    check("     one process, no tool", "-p" in args and "--no-session-persistence" in args and ("--tools" not in args or args[args.index("--tools") + 1] == ""),
          str(args))

    done = improve("/review teh last change")
    check("a leading /command kept in front", done.get("after", "").startswith("/review Better: "), json.dumps(done))
    done = improve("say it", translate=True)
    check("translate asked only when told", "in English" in calls()[-1]["stdin"] and "in English" not in calls()[0]["stdin"], calls()[-1]["stdin"][-400:])

    for refused in ("", "   ", "!rm -rf x", ":q"):
        answer = improve(refused)
        check(f"never rewritten: {refused!r}", answer.get("state") == "refused" and '"ok": false' in answer.get("note", ""), json.dumps(answer))

    lost = improve("BREAK `this` please")
    check("a kept part lost: nothing given", lost.get("state") == "failed" and lost.get("after") == "" and "kept" in lost.get("note", ""), json.dumps(lost))

    doubt = improve("DOUBT which", session=sid)
    check("a doubt: asked", doubt.get("state") == "asking" and c.wait(lambda: len(pending(sid)) == 1, 10), json.dumps([doubt, pending(sid)]))
    asked_q = pending(sid)[0] if pending(sid) else {}
    c.ask({"cmd": "allow", "session": sid, "request_id": asked_q.get("request_id", ""), "answers": {"Which one?": "Second"}})
    check("     rewritten with the answer", c.wait(lambda: job(doubt.get("id", "")).get("state") == "done", 20)
          and "Second" in calls()[-1]["stdin"], json.dumps(job(doubt.get("id", ""))))
    check("nothing sent to the session", c.prompts() == before, str(c.prompts()))
    for origin in ("mcp", "helper"):
        answer = c.ask({"cmd": "improve", "action": "start", "text": "by a model", "origin": origin})
        check(f"origin {origin}: refused", answer.get("ok") is False, json.dumps(answer)[:200])

    # the terminal: /improve shows before / after, Enter replaces the field (not sent), /improve revert gives it back
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(BIN, [BIN, "--tty"], c.env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 45, 150, 0, 0))
    screen = pyte.Screen(150, 45)
    feed = pyte.ByteStream(screen)
    def pump(sec: float) -> str:
        end = time.time() + sec
        while time.time() < end:
            if select.select([fd], [], [], 0.05)[0]:
                try:
                    feed.feed(os.read(fd, 1 << 16))
                except OSError:
                    break
        return "\n".join(line.rstrip() for line in screen.display)
    def key(keys: bytes, sec: float = 1.0) -> str:
        os.write(fd, keys)
        return pump(sec)
    try:
        if "asked again at the next start" in pump(5):
            os.write(fd, b"n")
        pump(1.5)
        os.write(fd, b"/improve typed in teh terminal")
        pump(0.8)
        text = key(b"\r", 4)
        check("the terminal: /improve shows yours and the rewrite", "rewritten" in text and "Better: typed in teh terminal" in text, text[-3000:])
        text = key(b"\r", 1.5)
        check("     Enter: in the field", "Better: typed in teh terminal" in text and "rewritten" not in text, text[-2000:])
        os.write(fd, b"\x15")  # the field emptied
        pump(0.5)
        os.write(fd, b"/improve revert")
        pump(0.8)
        text = key(b"\r", 1.5)
        check("     /improve revert: yours back", "typed in teh terminal" in text and "Better: typed in teh terminal" not in text, text[-2000:])
        check("     never sent", c.prompts() == before, str(c.prompts())[-600:])
    finally:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
