#!/usr/bin/env python3
# The question popup of the terminal never locks it: the keys of xcluster pass through it (F9 the settings, Ctrl+T a new session, Ctrl+N another session...), the
# question still waiting and its popup back on its session; Alt+Q puts it aside (a chip in the bar, Alt+Q or a click on it to come back, from another session too);
# Alt+C opens its chat (Ctrl+T is the new session, like everywhere); Other and the chat are the editor of the prompt right in the popup (completion, long pastes as
# blocks), the prompt typed before kept aside; Enter on Other of a multi choice ticks / unticks it, its box drawn as it is; Alt+R tells the session asking
# (the tool ask), which rewrites the questions in place (⚠ on an answer adapted); n writes a note on an option; Ctrl+↑ / ↓ scroll a tall preview;
# the screen behind the popup hovered and scrolled as without it; a review taller than its room scrolls, Submit / Cancel in sight.
# Usage: tests/ask/question_aside.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The question popup: the rest of xcluster usable, put aside, back."""
import fcntl
import json
import os
import pty
import re
import select
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import termios
import time

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

ROOT = tempfile.mkdtemp(prefix="xc-questionaside-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
failed = False
used = 0

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

class Term:
    def __init__(self, env: dict) -> None:
        self.ended = False
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], env)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 50, 160, 0, 0))
        self.screen = pyte.Screen(160, 50)
        self.stream = pyte.ByteStream(self.screen)

    def pump(self, sec: float) -> None:
        end = time.time() + sec
        while time.time() < end:
            if select.select([self.fd], [], [], 0.05)[0]:
                try:
                    chunk = os.read(self.fd, 1 << 16)
                except OSError:
                    return
                try:
                    self.stream.feed(chunk)
                except TypeError:
                    pass

    def first_frame(self) -> None:
        # the interface drawn (a build with sanitizers on a busy machine: seconds), the map of this computer asked at its start answered
        end = time.time() + 40
        while time.time() < end and "xcluster" not in self.text():
            self.pump(0.2)
        self.pump(1.5)
        if "asked again at the next start" in self.text():
            self.send(b"n", 1.5)

    def text(self) -> str:
        return "\n".join(line.rstrip() for line in self.screen.display)

    def send(self, data: bytes, wait: float = 0.6) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def paste(self, text: str, wait: float = 1.0) -> None:
        self.send(b"\x1b[200~" + text.encode() + b"\x1b[201~", wait)

    def alive(self) -> bool:
        if self.ended:
            return False
        self.ended = os.waitpid(self.pid, os.WNOHANG)[0] != 0
        return not self.ended

    def wait_for(self, word: str, sec: float) -> float:
        began = time.time()
        while time.time() - began < sec:
            self.pump(0.1)
            if word in self.text():
                return time.time() - began
        return -1.0

    def kill(self) -> None:
        if self.alive():
            os.kill(self.pid, signal.SIGKILL)
            os.waitpid(self.pid, 0)
            self.ended = True

class Box:
    def __init__(self, extra: str = "") -> None:
        global used
        used += 1
        self.T = f"{ROOT}/{used}"
        T = self.T
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
        self.env.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
                        HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", TERM="xterm-256color", XCLUSTER_NO_SUPERVISOR="1")
        for folder in ("cfg", "data", "run", "cache", "home", "work"):
            os.makedirs(f"{T}/{folder}", mode=0o700)
        open(f"{T}/fake.log", "w", encoding="utf-8").close()
        with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
            config.write('[global]\nenabled = false\n[ui]\nnotify = false\nstart_menu = false\nmachine_days = 0\n[user]\nnickname = "t"\nemail = "t@t.t"\nnotes = "t"\neditor = "vi"\nlanguage = "en"\n'
                         f'[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n' + extra)
        self.core = subprocess.Popen([BIN, "serve", "--no-global"], env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for _ in range(100):
            if os.path.exists(f"{T}/sock"):
                break
            time.sleep(0.1)
        time.sleep(0.5)
        self.term = None

    def ask(self, request: dict) -> dict:
        s = socket.socket(socket.AF_UNIX)
        s.settimeout(60)
        s.connect(f"{self.T}/sock")
        s.sendall((json.dumps(request) + "\n").encode())
        data = b""
        while not data.endswith(b"\n"):
            chunk = s.recv(1 << 20)
            if not chunk:
                break
            data += chunk
        s.close()
        return json.loads(data or b"{}")

    def terminal(self, wait: float = 4) -> Term:
        self.term = Term(self.env)
        self.term.pump(wait)
        self.term.first_frame()
        return self.term

    def close(self) -> None:
        if self.term is not None:
            self.term.kill()
        if self.core.poll() is None:
            self.core.terminate()
            try:
                self.core.wait(15)
            except subprocess.TimeoutExpired:
                self.core.kill()
        stop_instance(self.T)

boxes = []
try:
    box = Box("[sessions]\nquestions_to_global = false\n")
    boxes.append(box)
    term = box.terminal(4)
    box.ask({"cmd": "showcase", "what": "questions", "platform": "tty"})
    term.pump(3)
    popup = lambda: "Other" in term.text() or "Type something" in term.text()
    waiting = lambda: bool((box.ask({"cmd": "ask"}).get("data") or {}).get("session"))
    for _ in range(4):
        if popup():
            break
        term.send(b"\x1bn", 1.5)  # Alt+N: the session asking
    check("the question popup", popup(), term.text()[-800:])
    check("     tells its keys: Alt+Q later, Alt+C its chat, the keys of xcluster still work", "Alt+Q: later" in term.text() and "Alt+C: chat about this" in term.text()
          and "the keys of xcluster still work" in term.text(), term.text()[-900:])

    # the screen behind the popup, as without it: the wheel over the list of sessions scrolls there (never the options of the question), a
    # session under the mouse lit
    cursor = (box.ask({"cmd": "ask"}).get("data") or {}).get("cursor")
    term.send(b"\x1b[<65;4;5M", 0.5)
    term.send(b"\x1b[<65;4;5M", 0.8)
    check("the wheel behind the popup: not its options", (box.ask({"cmd": "ask"}).get("data") or {}).get("cursor") == cursor and popup(),
          json.dumps(box.ask({"cmd": "ask"}).get("data"))[:200])
    rows = [y for y, line in enumerate(term.screen.display) if re.search(r"\[\d+\]│", line[:32])]
    lit = lambda y: [(term.screen.buffer[y][x].bg, term.screen.buffer[y][x].bold) for x in range(2, 12)]
    before = lit(rows[0]) if rows else []
    if rows:
        term.send(("\x1b[<35;5;%dM" % (rows[0] + 1)).encode(), 1.0)
    check("     a session behind it hovered: lit", bool(rows) and lit(rows[0]) != before and popup(), str(rows) + term.text()[:600])

    # F9 in the popup: the settings, the question waiting; closed: the popup back
    term.send(b"\x1b[20~", 1.5)
    check("F9 in the popup: the settings", "Keys" in term.text() and not popup(), term.text()[-600:])
    check("     the question still waits", waiting())
    term.send(b"\x11", 1.2)  # the quit key in the settings: closed
    check("     closed: the popup back on its session", popup(), term.text()[-600:])

    # Alt+Q: put aside, a chip in the bar; Alt+Q again: back
    term.send(b"\x1bq", 1.2)
    check("Alt+Q: the popup put aside", not popup() and waiting(), term.text()[-600:])
    check("     a chip in the bar", "asks (Alt+Q)" in term.text(), term.text()[:400])
    term.pump(1.5)
    check("     not back by itself", not popup(), term.text()[-600:])
    term.send(b"\x1bq", 1.2)
    check("Alt+Q again: back", popup(), term.text()[-600:])

    # Ctrl+N: another session, the popup out of the way; Alt+Q from there: back on the session asking
    term.send(b"\x0e", 1.5)
    check("Ctrl+N in the popup: another session, the question waiting", not popup() and waiting() and "asks (Alt+Q)" in term.text(), term.text()[-600:])
    term.send(b"\x1bq", 1.5)
    check("     Alt+Q there: back on the session asking, its popup", popup(), term.text()[-600:])

    # Ctrl+T: a new session (not the chat any more); Alt+C: the chat
    term.send(b"\x14", 1.2)
    check("Ctrl+T in the popup: the new session asked", "New session" in term.text() and not popup(), term.text()[-600:])
    term.send(b"\x1b", 1.2)
    check("     Esc: the popup back", popup(), term.text()[-600:])
    term.send(b"\x1bc", 1.0)
    check("Alt+C: its chat", "chat ›" in term.text(), term.text()[-600:])
    term.send(b"/he", 1.0)
    check("     / in it: its own commands, none of the session", "the commands of this chat" in term.text() and "this chat" in term.text(), term.text()[-900:])
    term.send(b"\r", 0.6)
    term.send(b"\r", 1.0)
    check("     /help sent: told by xcluster in the chat, never sent", "never sent to its model nor to the session" in term.text() and "/clear" in term.text()
          and not (box.ask({"cmd": "ask"}).get("data") or {}).get("chatting"), term.text()[-900:])
    term.send(b"/clear\r", 1.0)
    check("     /clear: the chat empty", (box.ask({"cmd": "ask"}).get("data") or {}).get("chat") == [] and "never sent to its model" not in term.text(), term.text()[-900:])
    term.send(b"\x1b", 0.8)
    check("the question answered by nobody yet", waiting())

    # Alt+S: a whole session about it - told in the popup; the showcase spends nothing (a real question opens one, tests/session/oneshot_input.py)
    check("Alt+S told: a whole session about it", "Alt+S: a whole session about it" in term.text(), term.text()[-900:])
    term.send(b"\x1bs", 1.2)
    check("     the showcase: told, nothing opened, the popup kept", "with a real question, this opens a whole session" in term.text() and popup(), term.text()[-900:])

    # a multi choice: Enter on Other ticks / unticks it like any option, never goes on (→ at the end of its text does)
    shown = lambda: box.ask({"cmd": "ask"}).get("data") or {}
    term.send(b"\r", 1.0)  # the first question (one choice): answered
    term.send(b"\x1b[B\x1b[B\x1b[B", 0.8)  # the cursor on Other
    term.send(b"my idea", 0.8)
    check("a multi choice, Other written: ticked", shown().get("index") == 1 and 3 in shown().get("picked", []), json.dumps(shown())[:300])
    term.send(b"\r", 1.0)
    check("     Enter on it: unticked, the question stays", shown().get("index") == 1 and 3 not in shown().get("picked", []) and shown().get("other") == "my idea",
          json.dumps(shown())[:300])
    check("     its box drawn unticked, its text kept", "[ ] 4. Other: my idea" in term.text(), term.text()[-900:])
    term.send(b"\r", 1.0)
    check("     Enter again: ticked", shown().get("index") == 1 and 3 in shown().get("picked", []), json.dumps(shown())[:300])
    check("     its box drawn ticked", "[x] 4. Other: my idea" in term.text(), term.text()[-900:])
    term.send(b"\x1b[C", 1.0)
    check("     → at the end of its text: the next question", shown().get("index") == 2, json.dumps(shown())[:300])

    # Other: the editor of the prompt right in the popup (completion, long pastes as blocks), the prompt typed before kept aside and back after
    question = lambda: "Anything to add?" in term.text()
    term.send(b"\x1bq", 1.0)  # aside: a draft typed in the prompt
    term.send(b"my draft", 0.8)
    term.send(b"\x1bq", 1.2)
    check("the third question, its popup back", question(), term.text()[-800:])
    term.send(b"\x1b[B", 0.8)  # the cursor on Other
    check("     on Other: its field tells its completion, the prompt typed waits aside", "@ file · / skill" in term.text() and "your prompt waits aside" in term.text()
          and "my draft" not in term.text(), term.text()[-900:])
    term.send(b"/hel", 1.2)
    if os.environ.get("SHOW"):
        print(term.text())
    check("     /: the completion of the commands in the popup", question() and "Tab complete" in term.text() and "/help" in term.text(), term.text()[-900:])
    term.send(b"\x1b", 0.8)
    check("     Esc: the list closed, the question still there", question() and "Tab complete" not in term.text() and waiting(), term.text()[-900:])
    term.send(b"\x7f\x7f\x7f\x7fhello world", 0.8)
    term.paste("\n".join(f"line {k}" for k in range(1, 7)), 1.5)
    if os.environ.get("SHOW"):
        print(term.text())
    other = shown().get("other", "")
    check("     a long paste: a block in the popup, the popup stays", question() and "Other: hello world[Pasted text #1 +6 lines]" in term.text(), term.text()[-900:])
    check("     the answer: the pasted text whole", other.startswith("hello world") and "line 6" in other, json.dumps(shown())[:300])
    term.send(b"\x1b[A", 1.0)
    check("     ↑: off Other, the prompt typed back", question() and "my draft" in term.text(), term.text()[-600:])
    term.send(b"\x1b[B", 1.0)
    check("     ↓: on Other again, its block back", "[Pasted text #1 +6 lines]" in term.text() and "my draft" not in term.text(), term.text()[-900:])

    # the chat about it: the editor of the prompt too, Enter sends it
    term.send(b"\x1bc", 1.0)
    check("Alt+C: the chat field", "chat ›" in term.text() and "Enter send · Esc back" in term.text(), term.text()[-600:])
    term.send(b"why this one?", 0.6)
    term.send(b"\r", 0.5)
    check("     Enter: its line while the answer comes (its time, like a session)", "✻ thinking… " in term.text(), term.text()[-900:])
    term.pump(1.5)
    check("     Enter: sent in the chat of the popup", question() and "why this one?" in term.text(), term.text()[-900:])
    term.send(b"\x1b", 1.0)
    check("     Esc: back to the options, the answer on Other kept", question() and "line 6" in shown().get("other", ""), json.dumps(shown())[:300])

    # the chat asked to fill: the permission first (Alt+Y, once for these questions), then filled without asking; never sent
    term.send(b"\x1bc", 1.0)
    term.send(b"fill it for me", 0.4)
    term.send(b"\r", 0.2)
    term.wait_for("the chat would fill", 6)
    check("the chat would fill: asked first, nothing filled", "⚠ the chat would fill: Q1 Window" in term.text() and "Alt+Y allow" in term.text()
          and "Window" not in json.dumps(shown().get("answers", {})), term.text()[-900:])
    term.send(b"\x1by", 1.5)
    state = shown()
    check("     Alt+Y: filled, its question shown, nothing sent", state.get("answers", {}).get(next(k for k in state.get("answers", {}) if k.startswith("Which interface")), "") == "Window"
          and state.get("index") == 0 and "the chat would fill" not in term.text() and waiting(), json.dumps(state)[:400])
    check("     its option marked in the popup", "› 2. Window" in term.text(), term.text()[-900:])
    term.send(b"\x1bc", 0.6)
    term.send(b"fill again", 0.4)
    term.send(b"\r", 0.2)
    end = time.time() + 6
    while time.time() < end and not any("(filled:" in m.get("text", "") for m in shown().get("chat", [])[-1:]):
        time.sleep(0.3)
    check("     allowed once: filled again without asking", "(filled: Q1 Window" in json.dumps(shown().get("chat", [])[-1:]) and "the chat would fill" not in term.text()
          and waiting(), json.dumps(shown().get("chat", [])[-2:])[:400])
    box.close()

    # Alt+R: told to the session asking (the tool ask of xcluster), in its own conversation: its call returns the message, the popup stays; the
    # session rewrites the questions in place, the answer of a reworded question marked ⚠
    box = Box('[sessions]\nquestions_to_global = false\n[agent]\nquestions = "xcluster"\n')
    boxes.append(box)
    sid = box.ask({"cmd": "spawn", "cwd": f"{box.T}/work", "name": "asker"})["data"]["id"]
    mcp = subprocess.Popen([BIN, "mcp"], env=dict(box.env, XCLUSTER_SESSION=sid), stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, cwd=box.T)
    assert mcp.stdin is not None and mcp.stdout is not None
    os.set_blocking(mcp.stdout.fileno(), False)
    rpc = {"n": 0, "buffer": b""}

    def call(method: str, params: dict) -> int:
        rpc["n"] += 1
        mcp.stdin.write((json.dumps({"jsonrpc": "2.0", "id": rpc["n"], "method": method, "params": params}) + "\n").encode())
        mcp.stdin.flush()
        return rpc["n"]

    def answer(rid: int, sec: float) -> dict:
        end = time.time() + sec
        while time.time() < end:
            while b"\n" in rpc["buffer"]:
                line, rpc["buffer"] = rpc["buffer"].split(b"\n", 1)
                message = json.loads(line)
                if message.get("id") == rid:
                    return message
            if select.select([mcp.stdout], [], [], 0.1)[0]:
                rpc["buffer"] += os.read(mcp.stdout.fileno(), 65536)
            if box.term is not None:
                box.term.pump(0.05)
        return {}

    answer(call("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "test", "version": "1"}}), 10)
    questions = [{"question": f"Pick {n}?", "header": f"P{n}", "options": [{"label": "Red", "description": "r"}, {"label": "Blue", "description": "b"}]} for n in (1, 2)]
    rid = call("tools/call", {"name": "ask", "arguments": {"questions": questions}})
    term = box.terminal(4)
    term.wait_for("Pick 1?", 8)
    check("a question of the tool ask: Alt+R offered", "Alt+R: tell asker" in term.text(), term.text()[-900:])
    box.ask({"cmd": "ask", "action": "choose", "option": 1})
    box.ask({"cmd": "ask", "action": "next"})
    term.pump(1.0)
    term.send(b"\x1br", 1.0)
    check("     Alt+R: the field to the session", "to asker ›" in term.text(), term.text()[-900:])
    for _ in range(10):  # wrapped over several rows: every row inside the border, its keys never cut (l); typed, not a paste
        term.send(("abcdefghij" * 3).encode(), 0.15)
    term.pump(0.8)
    lines = term.screen.display
    head = next((line for line in lines if "to asker ›" in line), "")
    border = head.find("│", head.find("to asker ›"))  # the right border of the popup
    wrapped = [line for line in lines if "abcdefghij" in line]
    check("     a long text: wrapped inside the popup, its keys whole", len(wrapped) >= 2 and border > 0 and "Enter send · Esc back" in term.text()
          and all(line.find("│", line.rfind("abcdefghij")) == border for line in wrapped), "\n".join(wrapped + [head]))
    term.send(b"\x7f" * 300, 1.0)
    term.send(b"reword the first", 0.4)
    term.send(b"\r", 0.2)
    told = answer(rid, 8)
    term.pump(0.8)
    check("     Enter: its call returns the message, the popup stays", "reword the first" in json.dumps(told) and "Pick 2?" in term.text()
          and "you → asker › reword the first" in term.text() and "rewrites the questions…" in term.text(), term.text()[-900:])
    update = (box.ask({"cmd": "ask"}).get("data") or {}).get("request_id", "")
    rewritten = [dict(questions[0], question="Pick one colour?", was=1, answer="adapt"), questions[1]]
    rid = call("tools/call", {"name": "ask", "arguments": {"update": update, "questions": rewritten, "reply": "reworded it"}})
    term.wait_for("reworded it", 8)
    term.pump(0.8)
    check("     rewritten in place: its reply, the reworded one marked ⚠", "⟲ asker › reworded it" in term.text() and "⚠ ◉" in term.text()
          and (box.ask({"cmd": "ask"}).get("data") or {}).get("answers", {}).get("Pick one colour?") == "Blue", term.text()[-900:])
    box.ask({"cmd": "ask", "action": "back"})
    term.pump(1.0)
    check("     its question: checked by the user", "its answer was adapted to the rewritten question" in term.text(), term.text()[-900:])
    term.send(b"\x1b", 0.8)  # the field to the session left: the options
    term.send(b"n", 0.8)  # on Blue, its answer
    check("n: a note on the option under the cursor", "✎ note: " in term.text() and "Enter keep · Esc leave" in term.text(), term.text()[-900:])
    term.send(b"a darker one", 0.4)
    term.send(b"\r", 0.8)
    state = box.ask({"cmd": "ask"}).get("data") or {}
    check("     Enter: kept, shown under its option", "✎ a darker one" in term.text() and {"question": 0, "option": 1, "text": "a darker one"} in state.get("notes", []),
          term.text()[-900:] + json.dumps(state.get("notes")))
    term.send(b"\x1b[A", 0.6)  # on the other option: a note typed, never validated (m)
    term.send(b"n", 0.8)
    term.send(b"never kept", 0.4)
    term.send(b"\x1b", 0.8)
    state = box.ask({"cmd": "ask"}).get("data") or {}
    check("     a note typed then Esc: dropped, never sent with the answer", "never kept" not in json.dumps(state) and "never kept" not in term.text()
          and len(state.get("notes", [])) == 1, json.dumps(state.get("notes")) + term.text()[-600:])
    term.send(b"n", 0.8)
    check("     opened again: empty", "✎ note: " in term.text() and "never kept" not in term.text(), term.text()[-600:])
    term.send(b"\x1b", 0.6)
    box.ask({"cmd": "ask", "action": "decline"})
    answer(rid, 5)

    # a preview taller than its pane: Ctrl+↓ / ↑ scroll it (the chat keeps PgUp / PgDn), back to its top on another option
    tall = "\n".join(f"row {k:03d}" for k in range(80))
    rid = call("tools/call", {"name": "ask", "arguments": {"questions": [{"question": "Which layout?", "header": "Layout", "options": [
        {"label": "Tall", "description": "t", "preview": tall}, {"label": "Short", "description": "s", "preview": "just one row"}]}]}})
    term.wait_for("row 000", 8)
    term.pump(0.6)
    check("a tall preview: its first rows, the rest told", "row 000" in term.text() and "more line(s) (Ctrl+↓" in term.text() and "row 079" not in term.text(), term.text()[-900:])
    term.send(b"\x1b[1;5B", 0.6)
    term.send(b"\x1b[1;5B", 0.8)
    check("     Ctrl+↓: scrolled", "▲ 6 line(s) above (Ctrl+↑)" in term.text() and "row 006" in term.text() and "row 005" not in term.text(), term.text()[-900:])
    term.send(b"\x1b[1;5A", 0.8)
    check("     Ctrl+↑: back up", "▲ 3 line(s) above" in term.text() and "row 003" in term.text(), term.text()[-900:])
    term.send(b"\x1b[B", 0.6)
    term.send(b"\x1b[A", 0.8)
    check("     another option and back: from its top", "row 000" in term.text() and "line(s) above" not in term.text(), term.text()[-900:])
    box.ask({"cmd": "ask", "action": "decline"})
    answer(rid, 5)

    # a review taller than its room: a part of the answers, the lines above and below told, Submit / Cancel always in sight; ↑ / ↓, PgUp / PgDn,
    # Home / End and the wheel scroll it
    longs = [{"question": f"Long {n}?", "header": f"L{n}", "options": [{"label": "Red", "description": "r"}, {"label": "Blue", "description": "b"}]} for n in range(1, 7)]
    rid = call("tools/call", {"name": "ask", "arguments": {"questions": longs}})
    term.wait_for("Long 1?", 8)
    for n in range(1, 7):
        box.ask({"cmd": "ask", "action": "choose", "option": 2})
        box.ask({"cmd": "ask", "action": "other", "text": f"answer{n} " + "word " * 80 + f"end{n}"})
        box.ask({"cmd": "ask", "action": "next"})
    term.pump(1.2)
    text = term.text()
    check("a review taller than its room: its first answers, the rest told, Submit in sight", "review your answers" in text and "L1 · Long 1?" in text
          and "more line(s) (↓ or the wheel)" in text and "end6" not in text and "1. Submit (Enter)" in text, text[-1800:])
    term.send(b"\x1b[A", 0.6)
    check("     ↑ at its top: still the review (← back to edit)", "review your answers" in term.text() and "line(s) above" not in term.text(), term.text()[-900:])
    term.send(b"\x1b[B", 0.4)
    term.send(b"\x1b[B", 0.8)
    check("     ↓: scrolled", "▲ 2 line(s) above (↑ or the wheel)" in term.text(), term.text()[-1800:])
    term.send(b"\x1b[F", 0.8)
    check("     End: the last answer, Submit still there", "end6" in term.text() and "more line(s)" not in term.text() and "1. Submit (Enter)" in term.text(), term.text()[-1800:])
    term.send(b"\x1b[H", 0.8)
    y = next((y for y, line in enumerate(term.screen.display) if "L2 · Long 2?" in line), -1)
    term.send(("\x1b[<65;60;%dM" % (y + 1)).encode(), 0.8)
    check("     the wheel over it: scrolled", y >= 0 and "▲ 3 line(s) above" in term.text(), str(y) + term.text()[-1800:])
    box.ask({"cmd": "ask", "action": "decline"})
    answer(rid, 5)
    mcp.kill()
    box.close()
finally:
    for box in boxes:
        box.close()
    stop_instance(ROOT)
sys.exit(1 if failed else 0)
