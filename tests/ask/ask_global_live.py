#!/usr/bin/env python3
# The questions given to the global session (Ctrl+G, Global answers) keep their popup open with the global session's turn shown live (its
# step, its time, the turn's time and tokens, its tools) instead of closing it with no news; answered there: closed; its turn over without an
# answer: the popup back to the user, told why; still answerable by the user meanwhile; given twice: refused.
# The terminal draws that turn in the popup and in the question bar (the popup put aside).
# Usage: tests/ask/ask_global_live.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The questions given to the global session: its work shown live in their popup."""
import fcntl
import json
import os
import pty
import select
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import termios
import time
from typing import Callable

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-askglobal-")
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude_ask.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", XCLUSTER_TEST="1", TERM="xterm-256color", XCLUSTER_DISCOVERY_PORT=str(35500 + (os.getpid() + 23) % 1500))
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

def until(test: Callable[[], bool], seconds: float = 8) -> bool:
    end = time.time() + seconds
    while time.time() < end:
        if test():
            return True
        time.sleep(0.1)
    return test()

def popup() -> dict:
    try:
        return ask({"cmd": "ask"}).get("data") or {}
    except OSError:
        return {}

def act(action: str, **more: object) -> dict:
    return ask(dict({"cmd": "ask", "action": action}, **more))

def state(sid: str) -> str:
    return ask({"cmd": "status", "session": sid}).get("data", {}).get("state", "")

class Term:
    """xcluster --tty in a pseudo terminal, its screen read by pyte."""

    def __init__(self):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], ENV)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 50, 160, 0, 0))
        self.screen = pyte.Screen(160, 50)
        self.stream = pyte.ByteStream(self.screen)

    def pump(self, sec: float) -> None:
        end = time.time() + sec
        while time.time() < end:
            if select.select([self.fd], [], [], 0.05)[0]:
                try:
                    self.stream.feed(os.read(self.fd, 65536))
                except OSError:
                    return

    def text(self) -> str:
        return "\n".join(line.rstrip() for line in self.screen.display)

    def send(self, data: bytes, wait: float = 0.8) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def alive(self) -> bool:
        return os.waitpid(self.pid, os.WNOHANG) == (0, 0)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def chat() -> str:
    return " | ".join(m.get("text", "") for m in popup().get("chat", []))

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = true\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[sessions]\nquestions_to_global = false\n[commands]\nclaude = "{FAKE}"\n')
core = subprocess.Popen([BIN, "serve"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
until(lambda: os.path.exists(f"{T}/sock"), 10)
time.sleep(1)
term = None
try:
    check("the global session up", until(lambda: state("g") == "idle", 20), state("g"))
    # its name in the prompt the global session gets: "wait me" - its fake turn runs 6 s, then ends without answering
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "wait me"})["data"]["id"]
    until(lambda: state(sid) == "idle", 10)
    ask({"cmd": "send", "session": sid, "text": "ask me"})  # its agent asks (AskUserQuestion): the popup
    check("a question: its popup", until(lambda: popup().get("session") == sid, 10), json.dumps(popup())[:200])
    check("     nothing at work on it", popup().get("global") is False and popup().get("work") is None, json.dumps(popup())[:300])
    term = Term()
    term.pump(4)
    if "asked again at the next start" in term.text():  # the map of this computer: not now
        term.send(b"n", 1)
    for _ in range(3):  # to the session asking: its popup
        if "Which colour for the logo?" in term.text() and "Ctrl+G: the global session answers" in term.text():
            break
        term.send(b"\x0e", 1.5)
    check("the terminal: its popup", "Ctrl+G: the global session answers" in term.text(), term.text()[-1500:])

    # --- given to the global session (Ctrl+G in the terminal): the popup stays, its turn live
    term.send(b"\x07", 0.3)
    p = popup()
    check("Global answers (Ctrl+G): given, the popup stays open", p.get("request_id", "") != "" and p.get("global") is True, json.dumps(p)[:300])
    check("     who is at it", (p.get("work") or {}).get("who") == "the global session" and (p.get("work") or {}).get("global") is True, json.dumps(p.get("work")))
    check("its turn live: its step, its times", until(lambda: (popup().get("work") or {}).get("working") is True, 4)
          and (popup().get("work") or {}).get("verb", "") != "" and "turn_ms" in (popup().get("work") or {}), json.dumps(popup().get("work")))
    first = (popup().get("work") or {}).get("turn_ms", 0)
    term.pump(1.2)
    check("     its time going on", (popup().get("work") or {}).get("turn_ms", 0) > first, f"{first} -> {(popup().get('work') or {}).get('turn_ms')}")
    screen = term.text()
    check("     the terminal: the popup open, the global session's turn live in it", "Which colour for the logo?" in screen and "⟲ the global session answers them" in screen
          and "(turn " in screen and "Ctrl+G: the global session answers" not in screen, screen[-2500:])
    term.send(b"\x1bq", 1)  # Alt+Q: put aside
    check("     put aside: its turn in the question bar", "⟲ the global session: " in term.text(), "\n".join(x for x in term.text().split("\n") if "question" in x))
    term.send(b"\x1bq", 0.3)
    check("     the user told, in its chat", "given to the global session" in chat(), chat())
    check("     given twice: refused", act("global").get("data", {}).get("done", "") == "the global session already answers them")
    check("     its prompt: every question, the way to answer", until(lambda: "session_allow" in open(f"{T}/fake.log", encoding="utf-8").read(), 5))

    # --- its turn over, nothing answered: the popup back to the user, told why
    check("its turn over without an answer: back to the user", until(lambda: popup().get("global") is False, 15) and popup().get("session") == sid,
          json.dumps(popup())[:300])
    check("     told why (its last words)", "ended its turn without answering them: waited" in chat(), chat())
    check("     nothing at work any more", popup().get("work") is None, json.dumps(popup().get("work")))

    # --- the global told to be critical (hidden: never in the popup); its answer fills the popup, nothing sent, the user submits (n, p)
    check("its prompt: told to be critical, hidden from the popup", "Be critical: do not validate everything" in open(f"{T}/fake.log", encoding="utf-8").read()
          and "Be critical" not in term.text() and "Be critical" not in chat(), chat()[-300:])
    act("global")
    rid = popup().get("request_id", "")
    told = ask({"cmd": "allow", "origin": "mcp", "session": sid, "request_id": rid, "answers": {"Which colour for the logo?": "blue"},
                "notes": {"Which colour for the logo?": {"blue": "a darker one"}}})
    check("the global answers: filled in the popup, not sent", (told.get("data") or {}).get("sent") is False, json.dumps(told)[:300])
    p = popup()
    check("     the popup still open: its answer, its note, the global no longer at it", p.get("request_id") == rid and p.get("global") is False
          and p.get("answers", {}).get("Which colour for the logo?") == "blue" and {"question": 0, "option": 1, "text": "a darker one"} in p.get("notes", []),
          json.dumps(p)[:500])
    check("     the user told to check and submit", "nothing sent - check every answer" in chat(), chat()[-300:])
    time.sleep(1.5)
    check("     nothing sent to its agent", not any(line.startswith("PROMPT ") and "control_response" in line and "blue" in line
                                                    for line in open(f"{T}/fake.log", encoding="utf-8")))

    # --- given again, answered by the user meanwhile: closed, the answer sent
    act("global")
    check("given again", popup().get("global") is True)
    act("choose", option=1)
    act("next")
    check("     answered here meanwhile: closed", until(lambda: popup() == {}, 10), json.dumps(popup())[:200])
    check("     the answer sent to its agent", until(lambda: any(line.startswith("PROMPT ") and "control_response" in line and "blue" in line
                                                          for line in open(f"{T}/fake.log", encoding="utf-8")), 10))
finally:
    if term is not None:
        term.kill()
    core.terminate()
    try:
        core.wait(15)
    except subprocess.TimeoutExpired:
        core.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
