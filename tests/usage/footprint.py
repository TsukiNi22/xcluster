#!/usr/bin/env python3
# What xcluster itself takes while idle: the memory (private pages + swap, smaps_rollup) and the CPU time of the core, of a terminal
# front-end and of an mcp helper, with 20 sessions holding long transcripts. An instance of its own (HOME, configuration, data,
# cache, socket), fake agents. The limits keep a regression from coming back (under a sanitizer, XC_SANITIZED: its shadow memory is
# most of what is taken, so the numbers are only printed).
# Usage: tests/usage/footprint.py [path/to/xcluster] [--window SECONDS] [--report]   (--report: the numbers only, nothing asserted)
"""Idle memory and CPU of the core, a front-end and an mcp helper."""
import json
import os
import pty
import select
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPORT = "--report" in sys.argv or bool(os.environ.get("XC_SANITIZED"))
WINDOW = int(sys.argv[sys.argv.index("--window") + 1]) if "--window" in sys.argv else 20
ARGS = [a for i, a in enumerate(sys.argv[1:], 1) if not a.startswith("--") and sys.argv[i - 1] != "--window"]
BIN = os.path.abspath(ARGS[0] if ARGS else os.path.join(HERE, "..", "..", "xcluster"))
FAKE = os.path.join(HERE, "..", "harness", "fake_claude_wake.py")
SESSIONS = 20
ENTRIES = 3000 # of each session, ~1 KB each: ~60 MB of logs
CARDS = 3      # of each session, a picture card with its preview inside, ~700 KB each: ~40 MB more
SETTLE = 40
LIMITS_MB = {"core": 80, "front-end": 100, "mcp": 14} # private + swap (measured in CI: 37, 79 and 10)
LIMIT_CPU = 3.0 # % of one core, each
T = tempfile.mkdtemp(prefix="xc-foot-")
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("XCLUSTER_", "XDG_", "ANTHROPIC_", "OPENAI_"))}
ENV.update(HOME=f"{T}/home", XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_CACHE_HOME=f"{T}/cache",
           XDG_RUNTIME_DIR=f"{T}/run", FAKE_CLAUDE_LOG=f"{T}/fake.log", DBUS_SESSION_BUS_ADDRESS=f"unix:path={T}/no-bus", TERM="xterm-256color",
           XC_NO_TRANSLATE="1", XCLUSTER_NO_SUPERVISOR="1")
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(60)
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

def serve(*extra: str) -> subprocess.Popen:
    core = subprocess.Popen([BIN, "serve", "--no-global", *extra], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(600):
        try:
            ask({"cmd": "hello"})
            break
        except (OSError, ValueError):
            time.sleep(0.1)
    return core

def stop(core: subprocess.Popen) -> None:
    core.terminate()
    try:
        core.wait(30)
    except subprocess.TimeoutExpired:
        core.kill()
        core.wait(30)

def memory(pid: int) -> float:
    # MB of the pages of this process alone, in ram or in swap
    total = 0
    with open(f"/proc/{pid}/smaps_rollup", encoding="utf-8") as rollup:
        for line in rollup:
            if line.startswith(("Private_Clean:", "Private_Dirty:", "Swap:")):
                total += int(line.split()[1])
    return total / 1024

def cpu(pid: int) -> float:
    with open(f"/proc/{pid}/stat", encoding="utf-8") as stat:
        fields = stat.read().rsplit(")", 1)[1].split()
    return sum(int(fields[i]) for i in (11, 12, 13, 14)) / os.sysconf("SC_CLK_TCK")

def threads(pid: int) -> dict[str, tuple[str, float, int]]:
    # of each thread: its name, its CPU seconds, how many times it went to sleep (its wake-ups)
    found: dict[str, tuple[str, float, int]] = {}
    for tid in os.listdir(f"/proc/{pid}/task"):
        try:
            with open(f"/proc/{pid}/task/{tid}/stat", encoding="utf-8") as stat:
                head, rest = stat.read().rsplit(")", 1)
            with open(f"/proc/{pid}/task/{tid}/status", encoding="utf-8") as status:
                wakes = next(int(line.split()[1]) for line in status if line.startswith("voluntary_ctxt_switches:"))
        except OSError:
            continue  # ended meanwhile
        fields = rest.split()
        found[tid] = (head.split("(", 1)[1], (int(fields[11]) + int(fields[12])) / os.sysconf("SC_CLK_TCK"), wakes)
    return found

def busiest(before: dict[str, tuple[str, float, int]], pid: int, span: float) -> str:
    # where the CPU of the window went, so that a failure names its thread
    spent = [(cpu_s - before.get(tid, ("", 0.0, 0))[1], wakes - before.get(tid, ("", 0.0, 0))[2], name)
             for tid, (name, cpu_s, wakes) in threads(pid).items()]
    return ", ".join(f"{name}: {used / span * 100:.2f}% {woken / span:.0f} wake-ups/s" for used, woken, name in sorted(spent, reverse=True)[:5])

def terminal() -> int:
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(BIN, [BIN, "--tty"], ENV)

    def drain() -> None:
        while True:
            try:
                if select.select([fd], [], [], 1)[0] and not os.read(fd, 65536):
                    return
            except OSError:
                return

    threading.Thread(target=drain, daemon=True).start()
    return pid

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
os.chmod(f"{T}/run", 0o700)
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n')

core = serve()
front = 0
helper = None
try:
    ids = [(ask({"cmd": "spawn", "cwd": f"{T}/work", "name": f"s{i}"}).get("data") or {}).get("id", "") for i in range(SESSIONS)]
    time.sleep(3)
    stop(core)
    for sid in ids:
        with open(f"{T}/data/logs/{sid}.jsonl", "a", encoding="utf-8") as log:
            for i in range(ENTRIES):
                log.write(json.dumps({"time": 1700000000 + i, "kind": 1, "text": f"entry {i} of {sid}: " + "a line of an answer. " * 48, "tool": "", "origin": ""}) + "\n")
            for i in range(CARDS):
                card = {"type": "file", "id": f"d{i}-{sid}", "auto": True, "files": [{"path": f"{T}/work/p{i}.png", "name": f"p{i}.png", "size": 525000,
                        "mime": "image/png", "preview": "iVBOR" * 140000, "preview_mime": "image/png"}]}
                log.write(json.dumps({"time": 1700000000 + ENTRIES + i, "kind": 7, "text": json.dumps(card), "tool": "", "origin": ""}) + "\n")
    core = serve("--restore")
    front = terminal()
    small: str = os.path.join(os.path.dirname(BIN), "xcluster-mcp")  # as a session starts it
    helper = subprocess.Popen([small if os.access(small, os.X_OK) else BIN, "mcp"], env=ENV, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(SETTLE)
    pids = {"core": core.pid, "front-end": front, "mcp": helper.pid}
    before = {name: cpu(pid) for name, pid in pids.items()}
    tasks = {name: threads(pid) for name, pid in pids.items()}
    began = time.time()
    time.sleep(WINDOW)
    span = time.time() - began
    for name, pid in pids.items():
        used = (cpu(pid) - before[name]) / span * 100
        held = memory(pid)
        print(f"{name}: {held:.1f} MB private + swap, {used:.2f}% CPU idle")
        if not REPORT:
            check(f"{name}: at most {LIMITS_MB[name]} MB", held <= LIMITS_MB[name], f"{held:.1f} MB")
            check(f"{name}: at most {LIMIT_CPU}% of a core idle", used <= LIMIT_CPU, f"{used:.2f}%; {busiest(tasks[name], pid, span)}")
finally:
    if front:
        os.kill(front, signal.SIGKILL)
    if helper:
        helper.kill()
    stop(core)
    subprocess.run(["rm", "-rf", T], check=False)
sys.exit(1 if failed else 0)
