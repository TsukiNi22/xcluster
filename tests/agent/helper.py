#!/usr/bin/env python3
# The helper chat: "?question" typed in a prompt goes to the helper (a one-shot model, never the session), "\?..." is a prompt of the
# session starting with "?", its conversation is kept (Esc, reopen, a restart), its /commands are its own, and it only reads: the core
# refuses every other command of its origin and its MCP server lists no writing tool.
# Usage: tests/agent/helper.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The helper chat: routed by "?", kept, read only."""
import fcntl
import json
import os
import pty
import re
import select
import signal
import struct
import subprocess
import termios
import time

import pyte

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import BIN, Core, check

c = Core("helper", '[ui]\nnotify = false\nmachine_days = 0\n[agent]\nrtk_hook = false\n[commands]\nclaude = "{AGENT}"\n', "fake_oneshot.py",
         {"FAKE_ONESHOT_SESSION": "fake_claude.py"}, enabled=True)
c.env["FAKE_ONESHOT_LOG"] = f"{c.T}/oneshot.log"

def calls() -> list:
    try:
        with open(f"{c.T}/oneshot.log", encoding="utf-8") as out:
            return [x for x in map(json.loads, out) if any(a.startswith("You are the helper of xcluster") for a in x["args"])]
    except OSError:
        return []

def chat() -> dict:
    return c.ask({"cmd": "helper", "action": "state"}).get("data") or {}

def texts() -> list:
    return [(m.get("role"), m.get("text")) for m in chat().get("messages", [])]

def say(text: str, **more: str) -> dict:
    return c.ask({"cmd": "helper", "action": "say", "text": text, **more})

def mcp(requests: list) -> list:
    # the MCP server started as the helper gets it (its environment in helper-mcp.json)
    env = dict(c.env, XCLUSTER_HELPER="1", XCLUSTER_SESSION="")
    out = subprocess.run([BIN, "mcp"], env=env, input="".join(json.dumps(r) + "\n" for r in requests), capture_output=True, text=True,
                         timeout=30, cwd=c.T)
    return [json.loads(line) for line in out.stdout.splitlines() if line.strip()]

try:
    c.start()
    sid = c.spawn("worker")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20)

    # a question: its own process, read tools only, the state of the cluster told, the session never sees it
    say("why is the worker idle", session=sid)
    check("the helper answers", c.wait(lambda: ("helper", "the answer of the model") in texts(), 20), json.dumps(chat()))
    asked = calls()[-1] if calls() else {"args": [], "stdin": ""}
    args = asked["args"]
    check("     one-shot: -p, nothing kept, Read/Grep/Glob and the MCP of xcluster", "-p" in args and "--no-session-persistence" in args
          and args[args.index("--tools") + 1] == "Read,Grep,Glob" and "--mcp-config" in args and "--strict-mcp-config" in args, str(args))
    check("     the sessions and the one looked at told", f"- {sid} worker" in asked["stdin"] and "<- the one the user looks at" in asked["stdin"],
          asked["stdin"][:600])
    check("     nothing sent to the session", not any("why is the worker idle" in p for p in c.prompts()), str(c.prompts()))
    with open(f"{c.T}/data/helper-mcp.json", encoding="utf-8") as out:
        server = json.load(out)["mcpServers"]["xcluster"]
    check("     its MCP server started as the helper", server["env"].get("XCLUSTER_HELPER") == "1" and server["env"].get("XCLUSTER_SESSION") == "",
          json.dumps(server))

    # the next question: the conversation told with it
    say("and now")
    c.wait(lambda: len(calls()) == 2 and not chat().get("busy"), 20)
    told = calls()[-1]["stdin"]
    check("the conversation goes on", "user: why is the worker idle" in told and "you: the answer of the model" in told and "user: and now" in told, told[-600:])

    # read only: the core refuses what writes, whatever the tool says
    for request in ({"cmd": "send", "session": sid, "text": "from the helper"}, {"cmd": "close", "session": sid}, {"cmd": "spawn", "cwd": f"{c.T}/work"},
                    {"cmd": "settings_set", "section": "global", "key": "leads", "value": "auto"}, {"cmd": "work_method", "action": "propose"}):
        answer = c.ask({**request, "origin": "helper"})
        check(f"origin helper: {request['cmd']} refused", answer.get("ok") is False and "only reads" in json.dumps(answer), json.dumps(answer)[:200])
    check("     a read command answered", c.ask({"cmd": "list", "origin": "helper"}).get("ok") is True)
    check("     the session untouched", c.listed(sid).get("state") == "idle" and not any("from the helper" in p for p in c.prompts()))
    listed = mcp([{"jsonrpc": "2.0", "id": 1, "method": "tools/list"}])
    tools = {t["name"] for t in listed[0].get("result", {}).get("tools", [])} if listed else set()
    check("its MCP server: the read tools", {"session_list", "session_read", "search", "settings_get"} <= tools, str(sorted(tools)))
    check("     no writing tool, no question tool", not tools & {"session_send", "session_spawn", "session_close", "settings_set", "ask", "heavy_run"},
          str(sorted(tools)))
    refused = mcp([{"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "session_send", "arguments": {"session": sid, "text": "by tool"}}}])
    check("     a writing tool called anyway: refused", bool(refused) and not any("by tool" in p for p in c.prompts()), json.dumps(refused)[:300])

    # its commands: never sent to its model
    before = len(calls())
    say("/help")
    say("/model sonnet")
    said = [text for role, text in texts() if role == "xcluster"]
    check("/help and /model: answered by xcluster", len(said) == 2 and "/clear" in said[0] and "sonnet" in said[1] and len(calls()) == before, str(said))
    say("with that model")
    c.wait(lambda: len(calls()) == before + 1 and not chat().get("busy"), 20)
    args = calls()[-1]["args"]
    check("     the model of this chat", "--model" in args and args[args.index("--model") + 1] == "sonnet", str(args))
    check("     the lines of xcluster not given to the model", "/model sonnet" not in calls()[-1]["stdin"], calls()[-1]["stdin"][-600:])

    # its text as written, what it does, stopped: what it wrote kept, the next question answered
    say("slow one")
    check("an answer coming: its text and its phase", c.wait(lambda: "part one" in chat().get("partial", "") and chat().get("phase") == "writing", 20),
          json.dumps(chat())[-600:])
    check("     asked at a time of the clock of the core", 0 <= chat().get("now", 0) - chat().get("since", 0) < 60000, json.dumps(chat())[-300:])
    check("     a second question meanwhile: refused", "still coming" in json.dumps(say("another")), json.dumps(texts()[-3:]))
    stopped = c.ask({"cmd": "helper", "action": "stop"}).get("data") or {}
    check("stop: nothing coming any more", stopped.get("done") is True and not chat().get("busy"), json.dumps(stopped))
    check("     what it wrote kept", "part one" in texts()[-1][1] and "(stopped)" in texts()[-1][1], str(texts()[-2:]))
    say("fail one")
    check("an error of the model: told in its words", c.wait(lambda: "usage limit reached" in texts()[-1][1] and not chat().get("busy"), 20), str(texts()[-2:]))

    # kept across a restart, emptied by /clear
    c.stop()
    c.start()
    check("kept across a restart", ("user", "why is the worker idle") in texts() and chat().get("model") == "sonnet", str(texts()))
    say("/clear")
    check("/clear: empty", chat().get("messages") == [] and not chat().get("busy"), json.dumps(chat()))
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20)

    # the terminal: "?question" opens the panel, Esc closes it, "?" reopens it with the conversation, "\?" is a prompt of the session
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
    def typed(text: str, sec: float = 1.0) -> str:
        os.write(fd, text.encode())
        pump(0.6)
        os.write(fd, b"\r")
        return pump(sec)
    try:
        if "asked again at the next start" in pump(5):
            os.write(fd, b"n")
        pump(1.5)
        text = typed("?typed in the terminal", 4)
        check("the terminal: ?question opens the helper", "typed in the terminal" in text and "the answer of the model" in text, text[-3000:])
        os.write(fd, b"\x1b")
        text = pump(1.5)
        check("     Esc: closed", "typed in the terminal" not in text, text[-1500:])
        text = typed("?", 1.5)
        check("     ? alone: reopened, the conversation kept", "typed in the terminal" in text, text[-3000:])
        text = typed("slow one", 3)  # typed in the window open: the question as it is, no "?" before it
        check("     its answer as written, the time going, the key to stop it", "part one" in text and re.search(r"writing… [1-9]\d*s", text) is not None
              and "stop" in text, text[-3000:])
        os.write(fd, b"\x03")
        text = pump(2)
        check("     Ctrl+C: stopped, the window stays", "(stopped)" in text and "Helper" in text, text[-3000:])
        os.write(fd, b"\x1b")
        pump(1)
        typed("\\?for the session", 3)
        check("     \\?: a prompt of the session starting with ?", c.wait(lambda: any("?for the session" in p for p in c.prompts()), 10)
              and not any("\\?for the session" in p for p in c.prompts()), str(c.prompts())[-600:])
        check("     the question never sent to a session", not any("typed in the terminal" in p for p in c.prompts()), str(c.prompts())[-600:])
    finally:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
