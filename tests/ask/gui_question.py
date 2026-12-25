#!/usr/bin/env python3
# The question dialog of the window (Qt, offscreen) is not modal: it runs in an event loop of its own, the window behind still answering; answered elsewhere it closes
# and the next question opens it again; the window ending while it is open (a signal, the application quitting) leaves the question waiting, never declined.
# Usage: tests/ask/gui_question.py [path/to/xcluster]   (default: <repository>/xcluster; built without its window: nothing run, ok)
"""The question dialog of the window: not modal, never declined by a quit."""
import json
import os
import signal
import socket
import subprocess
import sys
import tempfile
import time
from typing import Callable
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-guiquestion-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home",
           FAKE_CLAUDE_LOG=f"{T}/fake.log", QT_QPA_PLATFORM="offscreen", XCLUSTER_NO_SUPERVISOR="1")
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
    return json.loads(data or b"{}")

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\nstart_menu = false\n[user]\nnickname = "t"\nemail = "t@t.t"\nnotes = "t"\neditor = "vi"\nlanguage = "en"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n[sessions]\nquestions_to_global = false\n')  # the question on its session: the one the showcase shows
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
window = None

def waiting() -> str:
    return (ask({"cmd": "ask"}).get("data") or {}).get("request_id", "")

def until(test: "Callable[[], bool]", sec: float) -> bool:
    end = time.time() + sec
    while time.time() < end:
        if test():
            return True
        time.sleep(0.2)
    return test()

try:
    for _ in range(100):
        if os.path.exists(f"{T}/sock"):
            break
        time.sleep(0.1)
    time.sleep(0.5)
    window = subprocess.Popen([BIN, "--gui"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    time.sleep(5)
    if window.poll() is not None:
        out = window.stderr.read().decode("utf-8", "replace")
        if "built without" in out or "no window" in out.lower() or "display" in out.lower():
            print("ok   no window here: not run (" + out[:120] + ")", flush=True)
            sys.exit(0)
    check("the window runs (offscreen)", window.poll() is None, str(window.poll()))
    # a question, its dialog; declined by another interface: closed, the window alive; the next one opens it again
    ask({"cmd": "showcase", "what": "questions", "platform": "gui"})
    check("a question waits", until(lambda: bool(waiting()), 10))
    time.sleep(2)
    first = waiting()
    ask({"cmd": "ask", "action": "decline"})
    check("declined elsewhere: gone, the window alive", until(lambda: waiting() != first, 10) and window.poll() is None, str(window.poll()))
    time.sleep(1)
    # questions sorted in categories: a tab each in its dialog; sent from another interface (Submit, the ones left told): closed, the window alive
    ask({"cmd": "showcase", "what": "categories", "platform": "gui"})
    check("questions in categories: their dialog (a tab each)", until(lambda: bool(waiting()), 10))
    time.sleep(2)
    sorted_ = waiting()
    check("     its dialog open: the window alive", window.poll() is None, str(window.poll()))
    ask({"cmd": "ask", "action": "submit", "now": True})
    check("     sent elsewhere: gone, the window alive", until(lambda: waiting() != sorted_, 10) and window.poll() is None, str(window.poll()))
    time.sleep(1)
    ask({"cmd": "showcase", "what": "questions", "platform": "gui"})
    check("the next question", until(lambda: bool(waiting()), 10))
    time.sleep(3)  # its dialog open (a timer of the window)
    second = waiting()
    check("     its dialog open: the window alive", window.poll() is None, str(window.poll()))
    # the window ended while the dialog is open: the question waits (the old modal dialog took the end as a Decline)
    window.send_signal(signal.SIGTERM)
    try:
        code = window.wait(20)
    except subprocess.TimeoutExpired:
        window.kill()
        code = "not ended in 20 s"
    check("a normal end with the dialog open", code == 0 or code == -15, str(code))
    time.sleep(1)
    check("     the question still waits (not declined by the quit)", waiting() == second, json.dumps(ask({"cmd": "ask"}).get("data"))[:300])
    check("the core alive", core.poll() is None, str(core.poll()))
finally:
    if window is not None and window.poll() is None:
        window.kill()
    core.terminate()
    try:
        core.wait(15)
    except subprocess.TimeoutExpired:
        core.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
