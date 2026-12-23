#!/usr/bin/env python3
# The tool ask of the MCP of xcluster (its questions without the limit of 4 of AskUserQuestion): offered with the sizes of the user, the popup
# opened in the session (a permission core-ask-*), the answers of the user given back to the call, a decline / a cancelled call / a question
# too big refused or closed, the other calls of the MCP answered while a question waits, its "chat about this" answered by the model, a progress
# while it waits (never dropped as silent), the same questions asked again going on in the popup already open, the user telling the session
# something (the call returns it) and the session rewriting its questions in place (update: answers kept, adapted, reset), a note on an option
# sent with its answer.
# Usage: tests/ask/ask_tool.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The tool ask of the MCP of xcluster."""
import json
import os
import select
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from typing import Callable

T = tempfile.mkdtemp(prefix="xc-ask-")
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_") and k not in ("MCP_TOOL_TIMEOUT", "CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", FAKE_CLAUDE_DELAY="30",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", FAKE_ONESHOT="chat-answer", XCLUSTER_DISCOVERY_PORT=str(34000 + os.getpid() % 1500))
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(10)
    s.connect(f"{T}/sock")
    s.sendall((json.dumps(request) + "\n").encode())
    data = b""
    while not data.endswith(b"\n"):
        chunk = s.recv(1 << 20)
        if not chunk:
            break
        data += chunk
    s.close()
    return json.loads(data)

class Mcp:
    """xcluster mcp as a sub-session runs it: JSON-RPC lines on its stdin / stdout."""

    def __init__(self, session: str):
        self.proc = subprocess.Popen([BIN, "mcp"], env=dict(ENV, XCLUSTER_SESSION=session, XCLUSTER_MCP_PROGRESS_SECONDS="1"), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     stderr=subprocess.DEVNULL, cwd=T)
        assert self.proc.stdin is not None and self.proc.stdout is not None
        self.stdin = self.proc.stdin
        self.stdout = self.proc.stdout
        self.buffer = b""
        self.n = 0
        self.notes: list = []  # the notifications read (progress...)

    def send(self, message: dict) -> None:
        self.stdin.write((json.dumps(message) + "\n").encode())
        self.stdin.flush()

    def call(self, method: str, params: dict) -> int:
        self.n += 1
        self.send({"jsonrpc": "2.0", "id": self.n, "method": method, "params": params})
        return self.n

    def wait(self, rid: int, seconds: float = 10) -> dict:
        end = time.time() + seconds
        while time.time() < end:
            while b"\n" in self.buffer:
                line, self.buffer = self.buffer.split(b"\n", 1)
                message = json.loads(line)
                if message.get("id") == rid:
                    return message
                if "method" in message:
                    self.notes.append(message)
            if select.select([self.stdout], [], [], 0.1)[0]:
                chunk = os.read(self.stdout.fileno(), 65536)
                if not chunk:
                    break
                self.buffer += chunk
        return {}

def text(answer: dict) -> str:
    return "".join(c.get("text", "") for c in answer.get("result", {}).get("content", []))

def pending(sid: str) -> list:
    return [p for p in ask({"cmd": "status", "session": sid}).get("data", {}).get("permissions", []) if p.get("request_id", "").startswith("core-ask-")]

def until(test: Callable[[], bool], seconds: float = 8) -> bool:
    end = time.time() + seconds
    while time.time() < end:
        if test():
            return True
        time.sleep(0.1)
    return False

def question(n: int, options: int) -> dict:
    return {"question": f"Question {n}?", "header": f"Q{n}", "options": [{"label": f"Option {k}", "preview": f"# Preview {k}"} for k in range(options)]}

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[agent]\nquestions = "xcluster"\nquestion_options = 6\nquestion_count = 3\n[commands]\nclaude = "{FAKE}"\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
mcp = None
try:
    until(lambda: os.path.exists(f"{T}/sock"), 10)
    time.sleep(1)
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "asker"})["data"]["id"]
    time.sleep(1)
    mcp = Mcp(sid)
    timeouts = [line.split() for line in open(f"{T}/fake.log", encoding="utf-8") if line.startswith("MCPENV")]
    check("claude never drops a call of ask as silent (its timeouts: a day)", bool(timeouts) and timeouts[-1][1:] == ["86400000", "86400000"], str(timeouts[-1:]))
    mcp.wait(mcp.call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}))
    tools = mcp.wait(mcp.call("tools/list", {})).get("result", {}).get("tools", [])
    tool = next((t for t in tools if t.get("name") == "ask"), {})
    check("the tool ask offered to a sub-session", bool(tool), json.dumps([t.get("name") for t in tools])[:300])
    check("its description tells the sizes of the user", "3 questions per call (per category with categories), 6 options per question, 8 categories per call" in tool.get("description", ""), tool.get("description", "")[-200:])
    argv = [line for line in open(f"{T}/fake.log", encoding="utf-8") if line.startswith("ARGV") and "--append-system-prompt" in line]
    check("its system prompt: never AskUserQuestion, the tool ask with the sizes", bool(argv) and "Questions to the user: the tool ask of xcluster" in argv[-1]
          and "never call it" in argv[-1] and "3 questions a call at most, 6 options a question at most" in argv[-1], argv[-1][-600:] if argv else "no ARGV")

    # --- more than 4 options and 2 questions: the popup, the answers given back
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 6), question(2, 5)]}})
    check("the question opened in the session", until(lambda: len(pending(sid)) == 1), json.dumps(pending(sid)))
    ping = mcp.wait(mcp.call("ping", {}), 3)
    check("the other calls answered while it waits", "result" in ping, json.dumps(ping))
    asked = pending(sid)[0] if pending(sid) else {}
    check("shown as the question popup", asked.get("tool") == "AskUserQuestion", json.dumps(asked))
    answer = ask({"cmd": "allow", "session": sid, "request_id": asked.get("request_id", ""), "answers": {"Question 1?": "Option 5", "Question 2?": "my own"}})
    check("the user answers it", answer.get("ok") is True, json.dumps(answer)[:200])
    result = mcp.wait(rid)
    check("the call gets the answers", "Option 5" in text(result) and "my own" in text(result) and not result.get("result", {}).get("isError"), json.dumps(result)[:300])
    check("the popup closed", until(lambda: not pending(sid)), json.dumps(pending(sid)))

    # --- too big for the user: refused at once, nothing shown
    result = mcp.wait(mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 7)]}}))
    check("7 options (6 at most) refused", result.get("result", {}).get("isError") is True and "6" in text(result), json.dumps(result)[:300])
    result = mcp.wait(mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(k, 2) for k in range(4)]}}))
    check("4 questions (3 at most) refused", result.get("result", {}).get("isError") is True and "3" in text(result), json.dumps(result)[:300])
    check("nothing shown for them", not pending(sid), json.dumps(pending(sid)))

    # --- "chat about this" on it: the model of the session answers (not the fixed text of a question of xcluster itself)
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 3)]}})
    until(lambda: len(pending(sid)) == 1)
    until(lambda: bool((ask({"cmd": "ask"}).get("data") or {}).get("session")))
    said = ask({"cmd": "ask", "action": "chat", "text": "which one would you pick?"})
    answered = []
    end = time.time() + 15
    while time.time() < end and not answered:
        answered = [m for m in (ask({"cmd": "ask"}).get("data") or {}).get("chat", []) if "chat-answer" in json.dumps(m)]
        time.sleep(0.2)
    chat = json.dumps((ask({"cmd": "ask"}).get("data") or {}).get("chat", []))
    check("chat about it: answered by the model", said.get("ok") is True and answered != [] and "comes from xcluster" not in chat, chat[:300])
    ask({"cmd": "ask", "action": "decline"})
    mcp.wait(rid)
    until(lambda: not pending(sid))

    # --- a progress while it waits (the client gave a token: Claude Code drops a call silent for 30 min), none after its answer
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 2)]}, "_meta": {"progressToken": "tok-7"}})
    until(lambda: len(pending(sid)) == 1)
    mcp.wait(-1, 3.5)
    beats = [n for n in mcp.notes if n.get("method") == "notifications/progress" and n.get("params", {}).get("progressToken") == "tok-7"]
    check("a progress every period while the user thinks", len(beats) >= 2 and beats[-1]["params"]["progress"] > beats[0]["params"]["progress"], json.dumps(mcp.notes)[:300])
    asked = pending(sid)[0] if pending(sid) else {}
    ask({"cmd": "allow", "session": sid, "request_id": asked.get("request_id", ""), "answers": {"Question 1?": "Option 1"}})
    result = mcp.wait(rid)
    mcp.notes.clear()
    mcp.wait(-1, 2.5)
    check("its answer, then no progress any more", "Option 1" in text(result) and not mcp.notes, json.dumps(mcp.notes)[:300])
    until(lambda: not pending(sid))

    # --- the same questions asked again (the client dropped the first call, its agent asks again): one popup, what was chosen kept, the answer
    # to the live call
    first = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 3), question(2, 3)]}})
    until(lambda: len(pending(sid)) == 1)
    until(lambda: bool((ask({"cmd": "ask"}).get("data") or {}).get("request_id")))
    ask({"cmd": "ask", "action": "choose", "option": 2})
    ask({"cmd": "ask", "action": "next"})
    ask({"cmd": "ask", "action": "other", "text": "half written"})
    before = (ask({"cmd": "ask"}).get("data") or {}).get("request_id", "")
    again = [dict(question(1, 3), options=[{"label": "Option 0b"}, {"label": "Option 1b"}, {"label": "Option 2b"}]), question(2, 3)]
    second = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": again}})
    gone = mcp.wait(first)
    check("the first call ends (its client gone)", "closed without an answer" in text(gone), json.dumps(gone)[:300])
    shown = ask({"cmd": "ask"}).get("data") or {}
    check("one popup, under the new call", len(pending(sid)) == 1 and shown.get("request_id") not in ("", before)
          and shown.get("request_id") == (pending(sid) or [{}])[0].get("request_id"), json.dumps(shown)[:300])
    check("what was chosen and typed kept", shown.get("index") == 1 and shown.get("other") == "half written"
          and "Option 2" in json.dumps(shown.get("answers", {})), json.dumps(shown)[:400])
    ask({"cmd": "ask", "action": "next"})
    ask({"cmd": "ask", "action": "next"})
    result = mcp.wait(second)
    check("the answers go to the live call", "Option 2" in text(result) and "half written" in text(result) and not result.get("result", {}).get("isError"),
          json.dumps(result)[:300])
    until(lambda: not pending(sid))

    # --- told during a turn: the session at work again while it rewrites them (its line, its turn live in the popup), waiting again on its update
    ask({"cmd": "send", "session": sid, "text": "mute"})  # a turn without a word until interrupted
    state = lambda: ask({"cmd": "status", "session": sid}).get("data", {}).get("state", "")
    until(lambda: state() == "working", 5)
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 2)]}})
    check("during a turn: asked, the session waits", until(lambda: len(pending(sid)) == 1) and until(lambda: state() == "permission", 3), state())
    until(lambda: (ask({"cmd": "ask"}).get("data") or {}).get("request_id", "") != "")
    ask({"cmd": "ask", "action": "tell", "text": "one more question"})
    mcp.wait(rid)
    shown = ask({"cmd": "ask"}).get("data") or {}
    check("     told: the session at work again, the question still open", until(lambda: state() == "working", 3) and len(pending(sid)) == 1
          and shown.get("telling") is True, f"{state()} {json.dumps({k: v for k, v in shown.items() if k not in ('questions', 'chat')})[:300]}")
    check("     its turn live in the popup", until(lambda: ((ask({"cmd": "ask"}).get("data") or {}).get("work") or {}).get("working") is True, 3)
          and ((ask({"cmd": "ask"}).get("data") or {}).get("work") or {}).get("verb", "") != "", json.dumps((ask({"cmd": "ask"}).get("data") or {}).get("work")))
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"update": shown.get("request_id", ""), "questions": [question(1, 2), question(2, 2)]}})
    check("     rewritten (update): it waits on them again", until(lambda: state() == "permission", 3), state())
    ask({"cmd": "ask", "action": "decline"})
    mcp.wait(rid)
    check("     declined: at work again", until(lambda: not pending(sid)) and until(lambda: state() == "working", 3), state())
    ask({"cmd": "interrupt", "session": sid})
    until(lambda: state() == "idle", 8)

    # --- told to the session (Alt+R): the call returns what the user wrote, the popup stays; the session rewrites the questions in place (update):
    # an answer on the same question kept as it is, one on a reworded question adapted (⚠), one on a question of another meaning reset
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 3), question(2, 3), question(3, 2)]}})
    until(lambda: len(pending(sid)) == 1)
    until(lambda: bool((ask({"cmd": "ask"}).get("data") or {}).get("request_id")))
    for option in (2, 1, 0):  # from 0: Option 2, Option 1, Option 0
        ask({"cmd": "ask", "action": "choose", "option": option})
        ask({"cmd": "ask", "action": "next"})
    told = ask({"cmd": "ask", "action": "tell", "text": "reword the first one and change the third"})
    result = mcp.wait(rid)
    shown = ask({"cmd": "ask"}).get("data") or {}
    asked_id = shown.get("request_id", "")
    check("told to the session: its call returns the message and the id", told.get("ok") is True and "reword the first one" in text(result)
          and asked_id in text(result) and "update" in text(result) and not result.get("result", {}).get("isError"), json.dumps(result)[:400])
    check("the popup stays, the session telling", len(pending(sid)) == 1 and shown.get("telling") is True and shown.get("review") is True, json.dumps({k: v for k, v in shown.items() if k not in ("questions", "chat")}))
    wrong = mcp.wait(mcp.call("tools/call", {"name": "ask", "arguments": {"update": "core-ask-999", "questions": [question(1, 2)]}}))
    check("an update of a question not open refused", wrong.get("result", {}).get("isError") is True and "no longer open" in text(wrong), json.dumps(wrong)[:300])
    rewritten = [dict(question(1, 3), question="Question 1 reworded?", was=1, answer="adapt"), question(2, 3),
                 dict(question(3, 2), question="Question 3 reworded?", was=3, answer="reset")]
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"update": asked_id, "questions": rewritten, "reply": "reworded the first, the third asked anew"}})
    until(lambda: "Question 1 reworded?" in json.dumps((ask({"cmd": "ask"}).get("data") or {}).get("questions", [])))
    shown = ask({"cmd": "ask"}).get("data") or {}
    answers = shown.get("answers", {})
    check("rewritten in place: the same popup", shown.get("request_id") == asked_id and len(pending(sid)) == 1 and shown.get("telling") is False, json.dumps(shown)[:300])
    check("the answer of the same question kept, the reworded one adapted (⚠), the reset one cleared", answers.get("Question 2?") == "Option 1"
          and answers.get("Question 1 reworded?") == "Option 2" and "Question 3 reworded?" not in answers and shown.get("adapted") == [0], json.dumps(shown)[:500])
    check("its reply in the popup, the question asked anew shown", "the third asked anew" in json.dumps(shown.get("chat", [])) and shown.get("review") is False
          and shown.get("index") == 2, json.dumps(shown)[:400])
    ask({"cmd": "ask", "action": "choose", "option": 1})
    ask({"cmd": "ask", "action": "next"})
    ask({"cmd": "ask", "action": "next"})
    result = mcp.wait(rid)
    check("the answers go to the call of the update", "Question 1 reworded?" in text(result) and "Option 2" in text(result) and "Question 3 reworded?" in text(result)
          and not result.get("result", {}).get("isError"), json.dumps(result)[:400])
    until(lambda: not pending(sid))

    # --- a note on an option (n, ✎): sent with its answer, one choice and several
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 3), dict(question(2, 3), multiSelect=True)]}})
    until(lambda: len(pending(sid)) == 1)
    until(lambda: bool((ask({"cmd": "ask"}).get("data") or {}).get("request_id")))
    ask({"cmd": "ask", "action": "note", "option": 1, "text": "  warm tones "})
    ask({"cmd": "ask", "action": "note", "question": 1, "option": 0, "text": "only the base"})
    ask({"cmd": "ask", "action": "note", "question": 1, "option": 2, "text": "never sent: not chosen"})
    shown = ask({"cmd": "ask"}).get("data") or {}
    check("the notes kept on their options", {"question": 0, "option": 1, "text": "warm tones"} in shown.get("notes", [])
          and len(shown.get("notes", [])) == 3 and shown.get("answers") == {}, json.dumps(shown.get("notes"))[:300])
    ask({"cmd": "ask", "action": "choose", "option": 1})
    ask({"cmd": "ask", "action": "next"})
    ask({"cmd": "ask", "action": "choose", "option": 0})
    ask({"cmd": "ask", "action": "choose", "option": 1})
    ask({"cmd": "ask", "action": "next"})
    ask({"cmd": "ask", "action": "next"})
    result = mcp.wait(rid)
    check("sent with their answers (the options chosen only)", "Option 1 (note: warm tones)" in text(result) and "Option 0 (note: only the base), Option 1" in text(result)
          and "not chosen" not in text(result), text(result)[:400])
    until(lambda: not pending(sid))

    # --- declined by the user: an error the agent reads
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 2)]}})
    until(lambda: len(pending(sid)) == 1)
    asked = pending(sid)[0] if pending(sid) else {}
    ask({"cmd": "allow", "session": sid, "request_id": asked.get("request_id", ""), "behavior": "deny"})
    result = mcp.wait(rid)
    check("a decline told to the call", result.get("result", {}).get("isError") is True and "declined" in text(result), json.dumps(result)[:300])

    # --- the call cancelled by the agent (its turn stopped): the popup closed
    rid = mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 3)]}})
    until(lambda: len(pending(sid)) == 1)
    mcp.send({"jsonrpc": "2.0", "method": "notifications/cancelled", "params": {"requestId": rid, "reason": "interrupted"}})
    result = mcp.wait(rid)
    check("the cancelled call ends", "cancelled" in text(result), json.dumps(result)[:300])
    check("its popup closed", until(lambda: not pending(sid)), json.dumps(pending(sid)))

    # --- the MCP gone while a question waits: the popup closed too
    mcp.call("tools/call", {"name": "ask", "arguments": {"questions": [question(1, 3)]}})
    until(lambda: len(pending(sid)) == 1)
    mcp.stdin.close()
    mcp.proc.wait(timeout=10)
    check("the MCP gone: its popup closed", until(lambda: not pending(sid)), json.dumps(pending(sid)))

    # --- not from a session: refused
    answer = ask({"cmd": "question_ask", "questions": [question(1, 2)]})
    check("the user cannot open one", answer.get("ok") is False, json.dumps(answer)[:200])
finally:
    if mcp and mcp.proc.poll() is None:
        mcp.proc.kill()
    core.terminate()
    try:
        core.wait(timeout=10)
    except subprocess.TimeoutExpired:
        core.kill()
    shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if failed else 0)
