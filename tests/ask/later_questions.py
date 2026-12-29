#!/usr/bin/env python3
# "Later" on a popup never blocks the chat: the call of the tool ask returns at once, AskUserQuestion and a tool permission are answered no with
# why and the turn goes on, each popup goes to the pending list (no popup until opened), is asked again on demand, its answers then sent as a
# message with the id of the question; kept over a restart of the core.
# Usage: tests/ask/later_questions.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The questions and requests put on later (the pending list)."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

c = Core("later", '[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[agent]\nquestions = "xcluster"\n[commands]\nclaude = "{AGENT}"\n',
         "fake_claude_ask.py")

def pending(sid: str) -> list:
    return c.listed(sid).get("permissions") or []

def popup(**request: object) -> dict:
    """The popup shown, after one action on it (none: as it is)."""
    return c.ask({"cmd": "ask", **request}).get("data") or {}

def state(sid: str) -> str:
    return c.listed(sid).get("state", "")

def idle(sid: str) -> bool:
    return c.wait(lambda: state(sid) == "idle", 15)

def told(*words: str) -> bool:
    return any(all(word in prompt for word in words) for prompt in c.prompts())

def question(text: str) -> dict:
    return {"question": text, "header": "Q", "options": [{"label": "Yes"}, {"label": "No"}]}

def tool(sid: str, cmd: str, **more: object) -> dict:
    """A command of the MCP of a session (the tool ask)."""
    return c.ask({"cmd": cmd, "origin": "sub", "tool": "ask", "owner": sid, **more}).get("data") or {}

try:
    c.start("--no-global")
    sid = c.spawn("asker", "hello")
    check("the session", idle(sid), str(c.listed(sid))[:300])

    # --- the tool ask: its call returns at once, answered later as a message
    qid = tool(sid, "question_ask", questions=[question("Ship it today?")], tool="ask").get("id", "")
    check("the tool ask: its popup", c.wait(lambda: popup().get("request_id") == qid, 10), str(popup())[:300])
    check("     a call waits", tool(sid, "question_wait", id=qid, seconds=1).get("done") is False)
    popup(action="later", session=sid, request_id=qid)
    done = tool(sid, "question_wait", id=qid, seconds=2)
    check("later: the call returns at once", done.get("done") is True and done.get("later") is True and done.get("id") == qid, str(done)[:300])
    check("     no popup, still in the pending list", c.wait(lambda: not popup().get("request_id") and [p.get("later") for p in pending(sid)] == [True], 10),
          str(popup())[:200] + str(pending(sid))[:300])
    check("     the session not waiting", state(sid) != "permission", state(sid))
    tool(sid, "question_cancel", id=qid)
    check("     its call dropped: it stays", [p.get("request_id") for p in pending(sid)] == [qid], str(pending(sid))[:300])
    popup(action="open", session=sid, request_id=qid)
    check("opened again", c.wait(lambda: popup().get("request_id") == qid, 10), str(popup())[:300])
    c.ask({"cmd": "allow", "session": sid, "request_id": qid, "answers": {"Ship it today?": "Yes"}})
    check("     answered: a message with the id and the question", c.wait(lambda: told("put on later", qid, "Ship it today?", "Yes"), 10), str(c.prompts()[-2:])[:500])
    check("     the list empty", c.wait(lambda: not pending(sid), 10), str(pending(sid))[:300])
    check("     idle", idle(sid), state(sid))

    # --- AskUserQuestion of the agent: answered no with why, a question of xcluster from then on
    c.ask({"cmd": "send", "session": sid, "text": "ask me"})
    check("AskUserQuestion: waiting", c.wait(lambda: state(sid) == "permission", 15), state(sid))
    popup(action="later", session=sid, request_id="ask-1")
    check("later: told to go on, the turn over", c.wait(lambda: "will be answered later" in c.log(), 10) and idle(sid), c.log()[-500:])
    kept = [p.get("request_id", "") for p in pending(sid)]
    check("     pending under an id of xcluster", len(kept) == 1 and kept[0].startswith("core-ask-"), str(kept))
    asked = kept[0] if kept else ""

    # --- a tool permission: refused for now, allowed later
    c.ask({"cmd": "send", "session": sid, "text": "perm me"})
    check("a tool request: waiting", c.wait(lambda: any(p.get("request_id") == "perm-1" for p in pending(sid)) and state(sid) == "permission", 15), str(pending(sid))[:300])
    popup(action="later", session=sid, request_id="perm-1")
    check("later: refused for now, the turn over", c.wait(lambda: "decide later" in c.log(), 10) and idle(sid), c.log()[-500:])
    check("     two pending", sorted(p.get("request_id", "") for p in pending(sid)) == sorted([asked, "perm-1"]), str(pending(sid))[:300])

    # --- a restart: both still pending, no popup
    c.stop()
    c.start("--no-global", "--restore")
    check("restarted: both still pending", c.wait(lambda: sorted(p.get("request_id", "") for p in pending(sid)) == sorted([asked, "perm-1"])
          and all(p.get("later") for p in pending(sid)), 25), str(pending(sid))[:500])
    check("     no popup by itself", not popup().get("request_id"), str(popup())[:300])
    c.ask({"cmd": "allow", "session": sid, "request_id": "perm-1", "behavior": "allow"})
    check("     the tool allowed later: told to run it", c.wait(lambda: told("I allow now", "rm -rf build"), 15), str(c.prompts()[-2:])[:500])
    check("     idle again", idle(sid), state(sid))
    c.ask({"cmd": "allow", "session": sid, "request_id": asked, "answers": {"Which colour for the logo?": "blue"}})
    check("     the question answered later", c.wait(lambda: told("put on later", asked, "blue"), 15), str(c.prompts()[-2:])[:500])
    check("     nothing left", c.wait(lambda: not pending(sid), 10), str(pending(sid))[:300])
finally:
    c.clean()
finish()
