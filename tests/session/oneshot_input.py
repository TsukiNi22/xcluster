#!/usr/bin/env python3
# The words of a conversation never on a command line (/proc/<pid>/cmdline is readable by every user of the computer): the automatic description, "Chat about this" and an audio made
# from a text give them on the input of their program. Each driver with a fake program: its arguments, what it reads, its answer used.
# Usage: tests/session/oneshot_input.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The text of a conversation on the input of a program, not in its arguments."""
import base64
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-oneshot-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
HERE = os.path.dirname(os.path.abspath(__file__))
FAKE = os.path.join(HERE, "..", "harness", "fake_oneshot.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", FAKE_ONESHOT_LOG=f"{T}/oneshot.log", FAKE_ONESHOT_SESSION="fake_claude_ask.py", OPENAI_API_KEY="k", PATH=f"{T}/bin:{os.environ['PATH']}")
SECRET = "my-secret-prompt-" + "s" * 40
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(30)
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

def calls() -> list:
    # the questions asked: not what the core asks a program of itself at any time (claude auth status, opencode auth list, its version)
    try:
        with open(f"{T}/oneshot.log", encoding="utf-8") as log:
            return [call for call in map(json.loads, log) if call["args"][:1] != ["auth"] and call["args"][:1] != ["--version"]]
    except OSError:
        return []

def wait_call(count: int, sec: float = 40) -> bool:
    end = time.time() + sec
    while time.time() < end and len(calls()) < count:
        time.sleep(0.2)
    return len(calls()) >= count

def summary(sid: str) -> str:
    return (ask({"cmd": "read", "session": sid}).get("data") or {}).get("summary", "")

def serve() -> subprocess.Popen:
    process = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd="/")
    for _ in range(100):
        if os.path.exists(f"{T}/sock"):
            try:
                ask({"cmd": "hello"})
                break
            except OSError:
                pass
        time.sleep(0.1)
    return process

def stop(process: subprocess.Popen) -> None:
    process.terminate()
    try:
        process.wait(20)
    except subprocess.TimeoutExpired:
        process.kill()
    if os.path.exists(f"{T}/sock"):
        os.unlink(f"{T}/sock")

def settings(describe_model: str) -> None:
    with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
        config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                     f'[sessions]\ndescribe = "model"\ndescribe_model = "{describe_model}"\nquestions_to_global = false\n[voice]\nsay_command = "{T}/bin/voice-say"\n'
                     f'[commands]\nclaude = "{T}/bin/claude"\ncodex = "{T}/bin/codex"\nopencode = "{T}/bin/opencode"\nqwen = "{T}/bin/qwen"\n')

for folder in ("cfg", "data", "run", "cache", "home", "work", "bin"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
for name in ("claude", "codex", "opencode", "qwen", "voice-say"):
    os.symlink(FAKE, f"{T}/bin/{name}")
core = None
try:
    # a description of each driver: the words on its input, none in its arguments, its answer kept
    settings("")
    core = serve()
    sid = (ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "worker"}).get("data") or {}).get("id", "")
    time.sleep(1)
    ask({"cmd": "send", "session": sid, "text": f"please do {SECRET}"})
    check("claude: asked for its description", wait_call(1), str(calls()))
    first = calls()[0] if calls() else {}
    check("claude: -p, its options", first.get("program") == "claude" and "-p" in first.get("args", []) and "--no-session-persistence" in first.get("args", []), json.dumps(first)[:300])
    check("claude: a system prompt of a few lines in place of the one of Claude Code", "--system-prompt" in first.get("args", [])
          and "small helper of xcluster" in first["args"][first["args"].index("--system-prompt") + 1], json.dumps(first.get("args"))[:300])
    check("claude: nothing of the conversation in its arguments", SECRET not in json.dumps(first.get("args", [])) and "12 words" not in json.dumps(first.get("args", [])), json.dumps(first.get("args"))[:300])
    check("claude: all of it on its input", SECRET in first.get("stdin", "") and "12 words at most" in first.get("stdin", ""), first.get("stdin", "")[:200])
    time.sleep(1)
    check("claude: its answer is the description", summary(sid) == "the answer of the model", summary(sid))
    found = subprocess.run(["grep", "-rl", SECRET, f"{T}/run"], capture_output=True, text=True, check=False).stdout
    check("no copy of it left", found == "", found[:200])

    # "Chat about this": the questions and the last messages too
    ask({"cmd": "send", "session": sid, "text": "ask me which colour"})
    for _ in range(40):
        if (ask({"cmd": "ask"}).get("data") or {}).get("session"):
            break
        time.sleep(0.25)
    before = len(calls())
    said = ask({"cmd": "ask", "action": "chat", "text": "what would you pick, another-secret?"})
    check("a chat about the question: sent", said.get("ok") is True, json.dumps(said)[:200])
    check("     its model asked", wait_call(before + 1), str(len(calls())))
    chat = calls()[before] if len(calls()) > before else {}
    check("     nothing of it in its arguments", "another-secret" not in json.dumps(chat.get("args", [])) and "Which colour" not in json.dumps(chat.get("args", [])) and SECRET not in json.dumps(chat.get("args", [])),
          json.dumps(chat.get("args"))[:300])
    check("     all of it on its input", "another-secret" in chat.get("stdin", "") and "Which colour" in chat.get("stdin", "") and SECRET in chat.get("stdin", ""), chat.get("stdin", "")[:200])
    model = chat.get("args", [])
    check("     a small model ([sessions] chat_model empty: haiku), never the one of the session", "--model" in model and model[model.index("--model") + 1] == "haiku",
          json.dumps(model)[:300])
    check("     its system prompt: short answers in the small box, Alt+S for more", "--system-prompt" in model and "6 lines at most" in model[model.index("--system-prompt") + 1]
          and "Alt+S" in model[model.index("--system-prompt") + 1], json.dumps(model)[:300])
    check("     streamed: its events as they come", "--output-format" in model and model[model.index("--output-format") + 1] == "stream-json"
          and "--include-partial-messages" in model, json.dumps(model)[:300])
    end = time.time() + 10
    answered = []
    coming = []
    while time.time() < end and not answered:
        state = ask({"cmd": "ask"}).get("data") or {}
        if state.get("chatting"):
            coming.append(state.get("chat_tokens", 0))
        answered = [m for m in state.get("chat", []) if "the answer of the model" in json.dumps(m)]
        time.sleep(0.2)
    check("     its tokens told while it comes", any(n > 0 for n in coming), str(coming))
    check("     its answer in the question: the text of its result", answered != [] and answered[-1].get("text") == "the answer of the model",
          json.dumps(ask({"cmd": "ask"}).get("data"))[:300])
    check("     told where the user is and what each question holds, how to fill", "The popup now:" in chat.get("stdin", "")
          and "The user is on question 1 of 1; 0 of 1 answered so far" in chat.get("stdin", "")
          and "Which colour for the logo?  <- the user is here: not answered yet; the cursor on" in chat.get("stdin", "") and "<fill>" in json.dumps(model), chat.get("stdin", "")[-600:])

    # asked to fill: what it fills waits for the permission (once for these questions), then filled without asking; never sent
    def chat_answer(text: str) -> dict:
        ask({"cmd": "ask", "action": "chat", "text": text})
        end = time.time() + 10
        while time.time() < end:
            state = ask({"cmd": "ask"}).get("data") or {}
            if not state.get("chatting") and state.get("chat", [{}])[-1].get("role") == "assistant":
                return state
            time.sleep(0.2)
        return {}
    state = chat_answer("please fill")
    check("asked to fill: waits for the permission, nothing filled", state.get("fill_pending") == "Q1 blue" and state.get("answers") == {}
          and "<fill>" not in json.dumps(state.get("chat")), json.dumps(state)[:400])
    done = ask({"cmd": "ask", "action": "fill", "allow": True}).get("data") or {}
    state = ask({"cmd": "ask"}).get("data") or {}
    check("     allowed: filled, remembered, nothing sent", "filled by the chat: Q1 blue" in done.get("done", "") and state.get("answers") == {"Which colour for the logo?": "blue"}
          and state.get("fill_allowed") is True and state.get("cursor") == 1 and state.get("session"), json.dumps(state)[:400])
    ask({"cmd": "ask", "action": "choose", "option": 0})
    state = chat_answer("please fill")
    check("     again: filled at once, without asking", state.get("fill_pending") == "" and "(filled: Q1 blue)" in state.get("chat", [{}])[-1].get("text", "")
          and state.get("answers", {}).get("Which colour for the logo?") == "blue" and state.get("session"), json.dumps(state)[:400])

    # [sessions] chat_model: a model alone of Anthropic (sonnet, claude-sonnet-5-5) is its model, never taken for the name of a provider
    for chosen in ("sonnet", "claude-sonnet-5-5"):
        ask({"cmd": "settings_set", "section": "sessions", "key": "chat_model", "value": chosen, "confirmed": True})
        state = chat_answer("and with " + chosen + "?")
        made = [call.get("args", []) for call in calls() if "and with " + chosen in call.get("stdin", "")]
        args = made[-1] if made else []
        check(f"chat_model = {chosen}: that model, not a provider", "--model" in args and args[args.index("--model") + 1] == chosen
              and "unknown provider" not in json.dumps(state.get("chat")), json.dumps(args)[:300] + " " + json.dumps(state.get("chat"))[-300:])
    ask({"cmd": "settings_set", "section": "sessions", "key": "chat_model", "value": "", "confirmed": True})
    made = [call.get("stdin", "") for call in calls() if "and with sonnet" in call.get("stdin", "")]
    check("     the popup told to it: its answer given", made != [] and "<- the user is here: answered: blue" in made[-1], (made or [""])[-1][-600:])

    # its own commands (/clear, /model, /help): this chat only, never sent to its model nor to the session
    sent = len(calls())
    now = lambda: ask({"cmd": "ask"}).get("data") or {}
    said = ask({"cmd": "ask", "action": "chat", "text": "/help"})
    last = (now().get("chat") or [{}])[-1]
    check("/help in the chat: its commands, a line of xcluster", said.get("ok") is True and last.get("role") == "xcluster" and "/clear" in last.get("text", "")
          and "/model" in last.get("text", ""), json.dumps(said)[:200] + " " + json.dumps(last)[:300])
    ask({"cmd": "ask", "action": "chat", "text": "/compact"})
    last = (now().get("chat") or [{}])[-1]
    check("     /compact: not one of its commands, nothing sent", last.get("role") == "xcluster" and "not a command of this chat" in last.get("text", ""), json.dumps(last)[:300])
    ask({"cmd": "ask", "action": "chat", "text": "/model opus"})
    last = (now().get("chat") or [{}])[-1]
    check("     /model opus: this chat only", last.get("role") == "xcluster" and "opus now (this chat only" in last.get("text", ""), json.dumps(last)[:300])
    check("     none sent to a model", len(calls()) == sent, str(len(calls()) - sent))
    state = chat_answer("which model now?")
    made = [call for call in calls() if "which model now?" in call.get("stdin", "")]
    args = made[-1].get("args", []) if made else []
    stdin = made[-1].get("stdin", "") if made else ""
    check("     its next message: with opus", "--model" in args and args[args.index("--model") + 1] == "opus", json.dumps(args)[:300])
    check("     the lines of xcluster never given to the model", "/compact" not in stdin and "not a command of this chat" not in stdin and "user: and with sonnet?" in stdin, stdin[-600:])
    ask({"cmd": "ask", "action": "chat", "text": "/clear"})
    state = now()
    check("     /clear: the chat empty, the question and its answer still there", state.get("chat") == [] and state.get("session") == sid
          and state.get("answers", {}).get("Which colour for the logo?") == "blue", json.dumps(state)[:400])
    told = open(f"{T}/fake.log", encoding="utf-8").read() if os.path.exists(f"{T}/fake.log") else ""
    check("     the session never told any of them", "/clear" not in told and "/compact" not in told and "/model opus" not in told, told[-300:])
    state = chat_answer("after it, another-secret?")
    check("     the chat goes on after it", [m.get("role") for m in state.get("chat", [])] == ["user", "assistant"], json.dumps(state.get("chat"))[:300])

    # Alt+S: a whole session about the question - the questions, the last messages and the chat in its first prompt, the question still waiting
    opened = ask({"cmd": "ask", "action": "session"})
    about = (opened.get("data") or {}).get("session", "")
    check("a session about the question: opened", opened.get("ok") is True and about != "" and about != sid, json.dumps(opened)[:300])
    listed = [s for s in (ask({"cmd": "list"}).get("data") or []) if s.get("id") == about]
    check("     named after the session asking", listed != [] and listed[0].get("name", "").startswith("worker-question"), json.dumps(listed)[:300])
    told = ""
    for _ in range(40):
        entries = (ask({"cmd": "transcript", "session": about, "from": 0, "count": 50}).get("data") or {}).get("entries", [])
        told = next((e.get("text", "") for e in entries if e.get("kind") in (0, "user")), "")
        if told:
            break
        time.sleep(0.25)
    check("     its first prompt: the questions, the last messages, the chat, never an answer of its own", "Which colour" in told and SECRET in told
          and "another-secret" in told and "never answer its questions yourself" in told, told[:300])
    check("     the question still waits", (ask({"cmd": "ask"}).get("data") or {}).get("session") == sid, json.dumps(ask({"cmd": "ask"}).get("data"))[:200])
    ask({"cmd": "ask", "action": "decline"})

    # an audio from a text: voice-say reads it
    before = len(calls())
    made = ask({"cmd": "display", "session": sid, "display": {"type": "audio", "text": "the words said aloud"}})
    check("an audio from a text: made", made.get("ok") is True, json.dumps(made)[:200])
    said = calls()[before] if len(calls()) > before else {}
    check("     voice-say, its options", said.get("program") == "voice-say" and "-o" in said.get("args", []) and "-e" in said.get("args", []), json.dumps(said)[:300])
    check("     the text not in its arguments", "words said" not in json.dumps(said.get("args", [])), json.dumps(said.get("args"))[:300])
    check("     the text on its input", said.get("stdin") == "the words said aloud", repr(said.get("stdin")))
    entries = (ask({"cmd": "transcript", "session": sid, "from": -20, "count": 20}).get("data") or {}).get("entries", [])
    audio = [json.loads(e["text"]) for e in entries if e["kind"] == "display" and '"audio"' in e["text"]]
    check("     its sound in the display", audio != [] and base64.b64decode(audio[-1].get("data", "")).startswith(b"RIFF"), str(audio)[:200])
    stop(core)

    # the other drivers: each with its own way to read its input
    for backend, program, options, answer in (("codex", "codex", ["exec", "-"], "the answer in its file"), ("opencode", "opencode", ["run"], "the answer of the model"),
                                               ("openai", "qwen", ["--auth-type"], "the answer of the model")):
        os.unlink(f"{T}/oneshot.log")
        for name in os.listdir(f"{T}/data/logs"):
            os.unlink(f"{T}/data/logs/{name}")
        if os.path.exists(f"{T}/data/state.json"):
            os.unlink(f"{T}/data/state.json")
        settings(backend)
        core = serve()
        sid = (ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "worker"}).get("data") or {}).get("id", "")
        time.sleep(1)
        ask({"cmd": "send", "session": sid, "text": f"please do {SECRET}"})
        ok = wait_call(1)
        one = next((c for c in calls() if c.get("program") == program), {})
        check(f"{program}: asked for its description", ok and one != {}, json.dumps(calls())[:300])
        check(f"{program}: its options", all(option in one.get("args", []) for option in options), json.dumps(one.get("args"))[:300])
        check(f"{program}: nothing of the conversation in its arguments", SECRET not in json.dumps(one.get("args", [])) and "12 words" not in json.dumps(one.get("args", [])), json.dumps(one.get("args"))[:300])
        check(f"{program}: all of it on its input", SECRET in one.get("stdin", "") and "12 words at most" in one.get("stdin", ""), one.get("stdin", "")[:200])
        time.sleep(1)
        check(f"{program}: its answer is the description", summary(sid) == answer, summary(sid))
        stop(core)
    core = None
finally:
    if core is not None:
        stop(core)
    stop_instance(T)
sys.exit(1 if failed else 0)
