#!/usr/bin/env python3
# A session kept warm whose prompt cache expired before a wake-up could run (the PC asleep, the core down, a wake-up failed): told once, then
# kept warm again by itself from its next turn - never a /keepwarm by hand. Its keep-warm turns stay in its context (its cache untouched) but
# are marked "warm" in its transcript (drawn as one dim line, their "ok" never read as its answer). Cache life 1 min, margin 16 s here.
# Usage: tests/usage/keep_warm_cooled.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Keep warm again by itself after a cool-down; its wake-ups marked in the transcript."""
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-warmcool-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude_wake.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV["XCLUSTER_KEEP_WARM_SECONDS"] = "60"  # a cache of 60 s for the tests (keep_warm_ttl: 5 / 60 min)
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", XCLUSTER_NO_SUPERVISOR="1")
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(15)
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

def wakes() -> int:
    with open(f"{T}/fake.log", encoding="utf-8") as log:
        return log.read().count("keep-warm")

def listed(sid: str) -> dict:
    return next((s for s in ask({"cmd": "list"}).get("data") or [] if s.get("id") == sid), {})

def serve() -> subprocess.Popen:
    process = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(100):
        if os.path.exists(f"{T}/sock"):
            break
        time.sleep(0.1)
    time.sleep(1)
    return process

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[sessions]\nkeep_warm = "chosen"\nkeep_warm_margin = 16\nkeep_warm_hours = 2\n[commands]\nclaude = "{FAKE}"\n')
core = serve()
try:
    sid = (ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "warm", "prompt": "hello"}).get("data") or {}).get("id", "s1")

    def idle(seconds: float = 20) -> bool:
        deadline = time.time() + seconds
        while time.time() < deadline and listed(sid).get("state") != "idle":
            time.sleep(0.5)
        return listed(sid).get("state") == "idle"

    check("answered", idle(), json.dumps(listed(sid))[:200])
    ask({"cmd": "keep_warm", "session": sid, "value": "on"})
    check("marked: kept warm (♨)", listed(sid).get("keep_warm") is True, json.dumps(listed(sid))[:200])
    time.sleep(1.5)
    core.terminate()
    core.wait(20)
    # the PC asleep for 100 s: its cache (60 s) expired with no wake-up
    away = 100
    with open(f"{T}/data/state.json", encoding="utf-8") as saved:
        state = json.load(saved)
    for spec in state["sessions"]:
        if spec["id"] == sid:
            spec["cached_at"] = int(time.time()) - away
            spec["used_at"] = int(time.time()) - away
    with open(f"{T}/data/state.json", "w", encoding="utf-8") as saved:
        json.dump(state, saved)
    with open(f"{T}/data/logs/{sid}.jsonl", encoding="utf-8") as log:
        lines = [json.loads(line) for line in log]
    with open(f"{T}/data/logs/{sid}.jsonl", "w", encoding="utf-8") as log:
        for line in lines:
            line["time"] -= away
            log.write(json.dumps(line) + "\n")
    if os.path.exists(f"{T}/sock"):
        os.remove(f"{T}/sock")
    core = serve()
    check("back: idle", idle(), json.dumps(listed(sid))[:200])
    deadline = time.time() + 25
    told = []
    while time.time() < deadline and not told:
        told = [n.get("text", "") for n in ask({"cmd": "notices"}).get("data") or [] if "prompt cache expired" in n.get("text", "")]
        time.sleep(1)
    check("told once, without asking for /keepwarm", len(told) == 1 and "/keepwarm" not in told[0] and "by itself" in told[0], json.dumps(told)[:300])
    check("left to cool: not woken up", wakes() == 0, str(wakes()))
    ask({"cmd": "send", "session": sid, "text": "a real prompt"})
    check("its next prompt answered", idle(), json.dumps(listed(sid))[:200])
    deadline = time.time() + 75
    while time.time() < deadline and wakes() == 0:
        time.sleep(1)
    check("kept warm again by itself (woken up before its new cache expires)", wakes() >= 1, str(wakes()))
    check("idle after its wake-up", idle(), json.dumps(listed(sid))[:200])
    time.sleep(1)
    with open(f"{T}/data/logs/{sid}.jsonl", encoding="utf-8") as log:
        entries = [json.loads(line) for line in log]
    at = next((i for i, e in enumerate(entries) if e.get("kind") == 0 and "keep-warm" in e.get("text", "")), -1)
    check("the wake-up prompt marked warm", at >= 0 and entries[at].get("origin") == "warm", json.dumps(entries[at] if at >= 0 else entries[-3:])[:400])
    answer = next((e for e in entries[at + 1:] if e.get("kind") == 1), {}) if at >= 0 else {}
    check("its answer marked warm too (hidden, never read as the answer)", answer.get("origin") == "warm", json.dumps(answer)[:300])
    real = [e for e in entries if e.get("kind") == 0 and "a real prompt" in e.get("text", "")]
    check("a real prompt never marked", len(real) == 1 and real[0].get("origin") != "warm", json.dumps(real)[:300])
    check("the core alive at the end", core.poll() is None)
finally:
    core.terminate()
    try:
        core.wait(10)
    except subprocess.TimeoutExpired:
        core.kill()
    stop_instance(T)
sys.exit(1 if failed else 0)
