#!/usr/bin/env python3
# Ctrl+C always stops the global session: blocked in a tool call, in the tool ask, on a permission request of its own, or with an agent that
# answers nothing (stopped by force by a second one). Its queued message is sent after each.
# Usage: tests/ask/interrupt_blocked.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The global session blocked, stopped by an interrupt."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

# the global session never asks by default (bypassPermissions): here it does, its permission request is what is interrupted
c = Core("stopg", '[global]\npermission_mode = "default"\n[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[agent]\nquestions = "xcluster"\n[commands]\nclaude = "{AGENT}"\n',
         "fake_claude_block.py", enabled=True)

def state() -> str:
    return c.listed("g").get("state", "")

def popup() -> dict:
    return c.ask({"cmd": "ask"}).get("data") or {}

def send(text: str) -> None:
    c.ask({"cmd": "send", "session": "g", "text": text})

def got(word: str) -> bool:
    return any(word in prompt for prompt in c.prompts())

def stop() -> None:
    c.ask({"cmd": "interrupt", "session": "g"})

def idle() -> bool:
    return c.wait(lambda: state() == "idle" and not c.listed("g").get("queued"), 15)

def said(what: str) -> bool:
    return what in c.session_log("g")

try:
    c.start()
    check("the global session", c.wait(lambda: state() == "idle", 20), str(c.listed("g"))[:300])

    # --- a tool call that never returns
    send("block me in a tool")
    check("blocked in a tool call", c.wait(lambda: got("block me in a tool") and state() == "working", 10), state())
    send("after the tool")
    stop()
    check("     interrupted: its queued message sent, idle", c.wait(lambda: got("after the tool"), 10) and idle(), state() + " " + c.log()[-500:])

    # --- the tool ask of xcluster open during its turn
    send("block me in ask")
    check("a turn running", c.wait(lambda: got("block me in ask"), 10), c.log()[-500:])
    asked = c.ask({"cmd": "question_ask", "origin": "mcp", "questions": [{"question": "Go on?", "header": "Q", "options": [{"label": "Yes"}, {"label": "No"}]}]})
    qid = (asked.get("data") or {}).get("id", "")
    check("     its question open", c.wait(lambda: popup().get("request_id") == qid, 10), str(popup())[:300])
    send("after the question")
    stop()
    check("     interrupted: its queued message sent, not stuck on the question", c.wait(lambda: got("after the question"), 10) and c.wait(lambda: not c.listed("g").get("queued"), 10),
          state() + " " + str(c.listed("g"))[:300])
    c.ask({"cmd": "allow", "session": "g", "request_id": qid, "answers": {"Go on?": "No"}})
    check("     idle once its question is answered", idle(), state() + " " + str(c.listed("g"))[:300])

    # --- a permission request of its own
    send("perm me")
    check("waiting on a permission", c.wait(lambda: state() == "permission", 10), state())
    send("after the permission")
    stop()
    check("     interrupted: the request dropped, its queued message sent", c.wait(lambda: got("after the permission"), 10) and idle()
          and not c.listed("g").get("permissions"), state() + " " + str(c.listed("g"))[:300])

    # --- an agent that answers nothing
    send("deaf me")
    check("a deaf agent", c.wait(lambda: got("deaf me") and state() == "working", 10), state())
    stop()
    check("     idle after a few seconds, the next step said", c.wait(lambda: said("/kill-session stops its agent by force") and state() == "idle", 10), c.session_log("g")[-500:])
    stop()
    check("     a second interrupt: its agent stopped by force", c.wait(lambda: said("stopped by force:"), 10) and idle(), c.session_log("g")[-500:])
    send("back again")
    check("     started again by the next message", c.wait(lambda: got("back again"), 20) and idle(), state() + " " + c.session_log("g")[-500:])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    if c.core is not None:
        c.core.terminate()
        try:
            c.core.wait(10)
        except Exception:
            c.core.kill()
finish()
