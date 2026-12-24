#!/usr/bin/env python3
# Nothing waits without a limit: messages queued behind an open question of the global session release it (put on later), permission requests
# first; the autonomous mode turned on releases an open one; a compaction is never cut; a silent turn is interrupted once; the pending questions
# come back when the mode ends; an interrupt that met the end of its turn says nothing; a request the global session never decides is set aside.
# Usage: tests/ask/autonomous_block.py [path/to/xcluster]   (default: <repository>/xcluster)
"""A blocked turn: released, told, never looped."""
import sys
import time
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

c = Core("block", '[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[sessions]\nstall_minutes = 1\n[agent]\nquestions = "xcluster"\n'
         '[commands]\nclaude = "{AGENT}"\n', "fake_claude_block.py", env={"XCLUSTER_TEST_STALL_MS": "3000"}, enabled=True)

def pending(sid: str) -> list:
    return c.listed(sid).get("permissions") or []

def popup(**request: object) -> dict:
    return c.ask({"cmd": "ask", **request}).get("data") or {}

def state(sid: str) -> str:
    return c.listed(sid).get("state", "")

def idle(sid: str) -> bool:
    return c.wait(lambda: state(sid) == "idle" and not c.listed(sid).get("queued"), 20)

def send(sid: str, text: str) -> None:
    c.ask({"cmd": "send", "session": sid, "text": text})

def got(*words: str) -> bool:
    return any(all(word in prompt for word in words) for prompt in c.prompts())

def place(word: str) -> int:
    """The rank of the first prompt received with `word` (-1: none)."""
    return next((i for i, prompt in enumerate(c.prompts()) if word in prompt), -1)

def interrupts() -> int:
    return sum(line.startswith("CONTROL ") and '"interrupt"' in line for line in c.log().splitlines())

def release() -> None:
    open(f"{c.T}/release", "w", encoding="utf-8").close()

def question(text: str) -> str:
    """A question of the global session (the tool ask): its id."""
    asked = c.ask({"cmd": "question_ask", "origin": "mcp", "questions": [{"question": text, "header": "Q", "options": [{"label": "Yes"}, {"label": "No"}]}]})
    return (asked.get("data") or {}).get("id", "")

def released(qid: str, seconds: float) -> dict:
    done: dict = {}
    c.wait(lambda: done.update(c.ask({"cmd": "question_wait", "origin": "mcp", "id": qid, "seconds": 1}).get("data") or {}) or done.get("done") is True, seconds)
    return done

def autonome(**options: object) -> None:
    c.ask({"cmd": "autonome", "action": "start", "options": options})

def quit_mode() -> None:
    c.ask({"cmd": "autonome", "action": "stop", "confirm": "quit"})

try:
    c.start()
    check("the global session", c.wait(lambda: state("g") == "idle", 20), str(c.listed("g"))[:300])

    # --- autonomous mode off: a question of the global open, messages and a permission request queued behind it
    send("g", "block me one")
    check("a turn running", c.wait(lambda: got("block me one"), 10), c.log()[-500:])
    first = question("Keep the old name?")
    check("     its question open", c.wait(lambda: popup().get("request_id") == first, 10), str(popup())[:300])
    for text in ("message one", "message two", "message three"):
        send("g", text)
    worker = c.spawn("worker", "perm me", mode="auto")
    check("     four waiting", c.wait(lambda: (c.listed("g").get("queued") or 0) >= 4, 15), str(c.listed("g"))[:300])
    done = released(first, 20)
    check("the watchdog: the question put on later, its call returns", done.get("later") is True, str(done)[:300])
    check("     told why", any("waits for your answer" in text for text in c.told("g")), str(c.told("g"))[-400:])
    release()
    check("     every message received", c.wait(lambda: all(got(word) for word in ("message one", "message two", "message three", "[permission request")), 20),
          str(c.prompts())[-900:])
    check("     the permission request first, then the order kept", 0 <= place("[permission request") <= place("message one") <= place("message two")
          <= place("message three"), str(c.prompts())[-900:])
    c.ask({"cmd": "allow", "session": worker, "request_id": (pending(worker) or [{}])[0].get("request_id", ""), "behavior": "deny"})
    check("     idle", idle("g") and idle(worker), state("g") + " " + state(worker))

    # --- the mode turned on with a question already open: released at once
    send("g", "block me two")
    check("a turn running", c.wait(lambda: got("block me two"), 10), c.log()[-500:])
    second = question("Ship it today?")
    check("     its question open", c.wait(lambda: popup().get("request_id") == second, 10), str(popup())[:300])
    autonome(permissions="deny", questions="later", global_questions="wait")
    done = released(second, 10)
    check("the mode on: the open question put on later", done.get("later") is True, str(done)[:300])
    release()
    check("     the turn over", idle("g"), state("g"))

    # --- the mode ends: both pending questions come back, their answers delivered
    check("two pending", sorted(p.get("request_id", "") for p in pending("g")) == sorted([first, second]), str(pending("g"))[:400])
    quit_mode()
    check("the mode over: offered again", c.wait(lambda: popup().get("request_id") in (first, second), 15), str(popup())[:300])
    c.ask({"cmd": "allow", "session": "g", "request_id": first, "answers": {"Keep the old name?": "Yes"}})
    c.ask({"cmd": "allow", "session": "g", "request_id": second, "answers": {"Ship it today?": "No"}})
    check("     both answers received", c.wait(lambda: got("put on later", first) and got("put on later", second), 15), str(c.prompts()[-3:])[-900:])
    check("     nothing left", c.wait(lambda: not pending("g"), 10) and idle("g"), str(pending("g"))[:300])

    # --- a compaction: an interrupt and a queued message wait for its end
    before = interrupts()
    send("g", "compact me")
    check("compacting", c.wait(lambda: got("compact me"), 10), c.log()[-500:])
    time.sleep(1)  # its status read by the core
    send("g", "after compaction")
    c.ask({"cmd": "interrupt", "session": "g"})
    check("     told, not cut past the limit", c.wait(lambda: any("compacted" in text for text in c.told("g")), 12) and interrupts() == before,
          str(c.told("g"))[-400:] + f" {interrupts() - before} interrupt(s)")
    release()
    check("over: the interrupt sent then", c.wait(lambda: interrupts() == before + 1, 10), f"{interrupts() - before} interrupt(s)")
    check("     the message delivered", c.wait(lambda: got("after compaction"), 10) and idle("g"), str(c.prompts()[-2:])[-600:])

    # --- a silent turn: interrupted once, told the second time
    before = interrupts()
    send("g", "silent me one")
    check("a silent turn", c.wait(lambda: got("silent me one"), 10), c.log()[-500:])
    send("g", "silent me two")
    check("interrupted, the message sent with why", c.wait(lambda: got("silent me two", "nothing was heard"), 20), str(c.prompts()[-2:])[-600:])
    send("g", "third message")
    check("     silent again: told only", c.wait(lambda: any("/kill-session" in text for text in c.told("g")), 20), str(c.told("g"))[-500:])
    check("     one interrupt only", interrupts() == before + 1, f"{interrupts() - before} interrupt(s)")
    c.ask({"cmd": "interrupt", "session": "g"})
    check("     the user's: the third received", c.wait(lambda: got("third message"), 15) and idle("g"), str(c.prompts()[-2:])[-600:])

    # --- an interrupt that met the end of its turn: no interrupt told
    send("g", "late me")
    check("a turn about to end", c.wait(lambda: got("late me"), 10), c.log()[-500:])
    c.ask({"cmd": "interrupt", "session": "g"})
    check("     over", idle("g"), state("g"))
    send("g", "after late")
    check("     the next prompt without the interrupt note", c.wait(lambda: got("after late"), 10)
          and "xcluster-interrupt" not in c.prompts()[place("after late")], str(c.prompts()[-1:])[-600:])

    # --- the mode on, permissions for the global session: never decided, set aside past the limit
    autonome(permissions="global", questions="later")
    judged = c.spawn("judged", "perm me")
    check("given to the global", c.wait(lambda: got("[autonomous mode: permission request"), 15), str(c.prompts()[-2:])[-600:])
    check("not decided: put on later past the limit", c.wait(lambda: any(p.get("later") for p in pending(judged)), 20), str(pending(judged))[:400])
    check("     its session goes on", idle(judged), state(judged))
    quit_mode()
finally:
    c.clean()
finish()
