#!/usr/bin/env python3
# What picking a /command or a skill costs, told by a badge in the completion: "local · 0 tok" (xcluster alone, the session not woken),
# "agent · 0 tok" (the agent answers without its model), "tokens" (a turn of the model); the same field for every interface (the web page reads
# it from the core), and the terminal draws the badges and their legend.
# Usage: tests/usage/slash_cost.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The cost badges of the / completion."""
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

T = tempfile.mkdtemp(prefix="xc-slashcost-")
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", FAKE_CLAUDE_DELAY="40", FAKE_CLAUDE_SKILLS="export", FAKE_CLAUDE_COMMANDS="export,context,compact", XCLUSTER_TEST="1", TERM="xterm-256color",
           XCLUSTER_DISCOVERY_PORT=str(35500 + (os.getpid() + 73) % 1500))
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

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
until(lambda: os.path.exists(f"{T}/sock"), 10)
time.sleep(1)
COMMAND = 3  # cluster::CompletionKind::Command
term = None
try:
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "w"})["data"]["id"]
    until(lambda: state(sid) == "idle", 10)
    time.sleep(2)  # its agent up: its skills and commands known
    items = ask({"cmd": "complete", "session": sid, "kind": COMMAND, "query": ""}).get("data") or []
    cost = {(i["label"], i.get("source")): i.get("cost") for i in items}
    check("every / entry has its cost", items and all(i.get("cost") in ("local", "agent", "tokens") for i in items), json.dumps(items)[:600])
    check("/clear of xcluster: local", cost.get(("clear", "local")) == "local", str(cost))
    check("/continue of xcluster (the session works): tokens", cost.get(("continue", "local")) == "tokens", str(cost))
    check("the agent's /context (its CLI, no model): agent", cost.get(("context", "built-in")) == "agent", str(cost))
    check("xcluster's /context: local", cost.get(("context", "local")) == "local", str(cost))
    check("the agent's /compact (the model writes it): tokens", cost.get(("compact", "built-in")) == "tokens", str(cost))
    check("a skill: tokens", any(i["label"] == "export" and i.get("source") == "local" and "Markdown" not in i.get("description", "") and i.get("cost") == "tokens"
                                 for i in items), json.dumps(items)[:600])
    term = Term()
    term.pump(3)
    if "asked again at the next start" in term.text():  # the map of this computer: not now
        term.send(b"n", 1)
    term.send(b"/cle", 1.2)
    row = next((line for line in term.text().split("\n") if "/clear" in line), "")
    check("the terminal: /clear drawn with its badge local · 0 tok", "local · 0 tok" in row, term.text()[-1500:])
    check("     the legend under the list", "the session not woken" in term.text(), term.text()[-1500:])
    term.send(b"\x15", 0.5)  # Ctrl+U: the prompt emptied
    term.send(b"/compa", 1.2)
    row = next((line for line in term.text().split("\n") if "/compact" in line), "")
    check("     /compact drawn with its badge tokens", "tokens" in row and "0 tok" not in row, term.text()[-1500:])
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
