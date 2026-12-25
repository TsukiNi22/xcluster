#!/usr/bin/env python3
# The smooth update and the background of the sessions: each background agent / shell is labelled at its start (safe | dangerous, a
# tag in the lists); an update stops none of them, young or old: the agent that runs them is handed over to the new version.
# Usage: tests/app/update_background.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Background items left running by an update."""
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude_agents.py")
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(t: str, request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(10)
    s.connect(f"{t}/sock")
    s.sendall((json.dumps(request) + "\n").encode())
    data = b""
    while not data.endswith(b"\n"):
        chunk = s.recv(1 << 20)
        if not chunk:
            break
        data += chunk
    s.close()
    return json.loads(data)

def run(description: str) -> tuple:
    # a session whose turn leaves an agent in the background described so; the update held: what was stopped, what was held
    t = tempfile.mkdtemp(prefix="xc-upbg-")
    for folder in ("cfg", "data", "run", "cache", "work", "out"):
        os.makedirs(f"{t}/{folder}")
    open(f"{t}/fake.log", "w", encoding="utf-8").close()
    with open(f"{t}/cfg/config.toml", "w", encoding="utf-8") as config:
        config.write('[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                     f'[commands]\nclaude = "{FAKE}"\n')
    env = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
    env.update(XCLUSTER_CONFIG_DIR=f"{t}/cfg", XCLUSTER_DATA_DIR=f"{t}/data", XCLUSTER_SOCKET=f"{t}/sock", XDG_RUNTIME_DIR=f"{t}/run",
               XDG_CACHE_HOME=f"{t}/cache", FAKE_CLAUDE_LOG=f"{t}/fake.log", FAKE_CLAUDE_OUT=f"{t}/out", FAKE_SHELL_SECONDS="30", FAKE_BG_DESC=description,
               XCLUSTER_TEST="1")
    core = subprocess.Popen([BIN, "serve", "--no-global"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(100):
            if os.path.exists(f"{t}/sock"):
                break
            time.sleep(0.1)
        time.sleep(0.5)
        sid = (ask(t, {"cmd": "spawn", "cwd": f"{t}/work", "name": "bg", "prompt": "go"}).get("data") or {}).get("id", "s1")
        agents = []
        deadline = time.time() + 20
        while time.time() < deadline and not any(a.get("taskId") == "task-bg" for a in agents):
            agents = ask(t, {"cmd": "agents", "session": sid}).get("data") or []
            time.sleep(0.5)
        label = next((a.get("label") for a in agents if a.get("taskId") == "task-bg"), None)
        held = ask(t, {"cmd": "upgrade", "action": "hold"})
        time.sleep(1.5)
        with open(f"{t}/fake.log", encoding="utf-8") as f:
            log = f.read()
        kept = json.load(open(f"{t}/data/held.json", encoding="utf-8")) if os.path.exists(f"{t}/data/held.json") else []
        return label, held.get("data"), log, kept
    finally:
        core.terminate()
        try:
            core.wait(20)
        except subprocess.TimeoutExpired:
            core.kill()
        stop_instance(t)

label, done, log, kept = run("Watch the tests")
check("a background agent labelled at its start: safe", label == "safe", str(label))
check("the update stops no background item: its agent handed over", '"task_id": "task-bg"' not in log and "stop_task" not in log, log[-400:])
check("nothing held to run again", not any("stopped your background" in k.get("text", "") for k in kept), json.dumps(kept)[:400])
check("none counted as restarted", str(done).endswith(" 0 restarted"), str(done))
label, done, log, kept = run("Deploy the site to production")
check("a dangerous one labelled so", label == "dangerous", str(label))
check("and never stopped either", '"task_id": "task-bg"' not in log, log[-400:])
sys.exit(1 if failed else 0)
