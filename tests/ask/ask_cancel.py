#!/usr/bin/env python3
# A request made from the question popup cancelled while under way (Ctrl+C, "cancel" on its progress line): the questions, the answers and what
# was typed back at once; a message still queued withdrawn, one already read told as cancelled, the late rewrite it asked dropped; a helper call
# stopped, a free answer being read forgotten, the answers of the global session refused; no turn of a session ever interrupted.
# Usage: tests/ask/ask_cancel.py [path/to/xcluster]   (default: <repository>/xcluster)
"""A request of the question popup cancelled while under way."""
import os
import shutil
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_harness import Core, check, finish  # noqa: E402

core = Core("askcancel", '[ui]\nnotify = false\nmachine_days = 0\n[sessions]\nquestions_to_global = false\n[agent]\nquestions = "xcluster"\n[commands]\nclaude = "{AGENT}"\n',
            "fake_claude.py", env={"FAKE_CLAUDE_DELAY": "90", "FAKE_ONESHOT": "helper-answer", "FAKE_ONESHOT_DELAY": "6"}, enabled=True)

def popup() -> dict:
    return core.ask({"cmd": "ask"}).get("data") or {}

def act(action: str, **more: object) -> dict:
    return core.ask({"cmd": "ask", "action": action, **more}).get("data") or {}

def state(sid: str) -> str:
    return core.listed(sid).get("state", "")

def question(text: str, **more: object) -> dict:
    return {"question": text, "header": "Q", "options": [{"label": "Blue"}, {"label": "Red"}], **more}

def opened(sid: str, questions: list, update: str = "") -> str:
    # the tool ask of its MCP, without a call waiting on it until question_wait
    request = {"cmd": "question_ask", "origin": "sub", "owner": sid, "tool": "ask", "questions": questions, "update": update}
    rid = (core.ask(request).get("data") or {}).get("id", "")
    core.wait(lambda: popup().get("request_id") == rid, 10)
    return rid

def waited(sid: str, rid: str) -> str:
    return str(core.ask({"cmd": "question_wait", "origin": "sub", "owner": sid, "tool": "ask", "id": rid, "seconds": 1}).get("data"))

def closed() -> None:
    act("decline")
    core.wait(lambda: popup().get("request_id", "") == "", 10)

try:
    core.start()
    core.interface()
    asker = core.spawn("asker")
    core.wait(lambda: state(asker) == "idle", 20)

    # --- nothing under way: nothing done
    rid = opened(asker, [question("Which colour?")])
    act("other", text="half written")
    before = popup()
    check("nothing under way: nothing cancelled", act("cancel").get("done") == "" and popup().get("other") == before.get("other"), str(popup())[:300])

    # --- the helper chat: its call stopped, what was typed given back
    act("chat", text="which one is better?")
    check("helper chat under way", core.wait(lambda: popup().get("chatting") is True and "ONESHOT " in core.log(), 10), str(popup())[:300])
    done = act("cancel")
    check("     cancelled: the text given back", done.get("what") == "chat" and done.get("text") == "which one is better?" and popup().get("chatting") is False, str(done))
    time.sleep(8)
    check("     its model call stopped, no answer later", "ONESHOTDONE" not in core.log() and "helper-answer" not in str(popup().get("chat")), str(popup().get("chat"))[:300])
    closed()

    # --- told to a busy session, no call waiting: still in its queue, taken out
    core.ask({"cmd": "send", "session": asker, "text": "mute"})
    core.wait(lambda: state(asker) == "working", 10)
    rid = opened(asker, [question("Which colour?")])
    time.sleep(9)  # no call polls it: what is told goes to the queue
    act("tell", text="reword it")
    check("told while busy: queued", core.wait(lambda: core.listed(asker).get("queued") == 1, 10), str(core.listed(asker))[:300])
    done = act("cancel")
    check("     cancelled: withdrawn from its queue, the text given back", done.get("what") == "tell" and done.get("text") == "reword it"
          and core.wait(lambda: core.listed(asker).get("queued") == 0, 5) and popup().get("telling") is False, f"{done} {core.listed(asker)}"[:300])
    check("     its turn never interrupted", state(asker) in ("working", "permission") and '"interrupt"' not in core.log(), state(asker))  # permission: its question still shown

    # --- told to a waiting call: cancelled before the call returned it, then after it was read
    waited(asker, rid)
    act("tell", text="shorter")
    act("cancel")
    check("cancelled before its call returned it: the call gets nothing of it", "shorter" not in waited(asker, rid), waited(asker, rid)[:200])
    act("tell", text="longer")
    check("told and read by its call", "longer" in waited(asker, rid), "")
    done = act("cancel")
    check("     cancelled after it was read", done.get("text") == "longer" and popup().get("telling") is False, str(done))
    opened_again = core.ask({"cmd": "question_ask", "origin": "sub", "owner": asker, "tool": "ask", "update": rid, "questions": [question("Rewritten too late?")]})
    time.sleep(0.5)
    check("     the late rewrite ignored", (opened_again.get("data") or {}).get("id") == rid and "Rewritten" not in str(popup().get("questions")), str(popup().get("questions")))
    check("     the answers still taken, the turn never interrupted", state(asker) == "permission" or state(asker) == "working", state(asker))
    core.ask({"cmd": "interrupt", "session": asker})
    core.wait(lambda: state(asker) in ("idle", "permission"), 10)
    closed()
    core.wait(lambda: state(asker) == "idle", 10)
    core.ask({"cmd": "send", "session": asker, "text": "go on"})
    check("     the session told of the cancel", core.wait(lambda: "cancelled what they last asked" in core.log(), 10), core.prompts()[-1:][0][:300] if core.prompts() else "")

    # --- a free answer being read by its session
    core.wait(lambda: state(asker) == "idle", 20)
    opened(asker, [question("Which colour?", other="interpret")])
    act("other", text="mute the blue one")
    act("next")
    check("free answer being read", core.wait(lambda: popup().get("reading", "") != "" and state(asker) == "working", 10), str(popup())[:300])
    done = act("cancel")
    check("     cancelled: the text back, nothing being read, its turn running", done.get("what") == "read" and done.get("text") == "mute the blue one"
          and popup().get("reading", "") == "" and state(asker) == "working", f"{done} {state(asker)}")
    core.ask({"cmd": "interrupt", "session": asker})
    core.wait(lambda: state(asker) == "idle", 10)
    closed()

    # --- given to the global session: its answers refused once cancelled
    core.wait(lambda: state("g") == "idle", 20)
    rid = opened(asker, [question("mute: which colour?")])
    act("global")
    check("given to the global session", core.wait(lambda: popup().get("global") is True and state("g") == "working", 10), f"{state('g')} {popup()}"[:300])
    done = act("cancel")
    check("     cancelled, its turn running", done.get("what") == "global" and popup().get("global") is False and state("g") == "working", f"{done} {state('g')}")
    refused = core.ask({"cmd": "allow", "origin": "mcp", "session": asker, "request_id": rid, "answers": {"mute: which colour?": "Blue"}})
    check("     its answers refused", refused.get("ok") is not True and "cancelled" in str(refused) and popup().get("request_id") == rid, str(refused)[:300])
    closed()
finally:
    core.stop()
    shutil.rmtree(core.T, ignore_errors=True)
finish()
