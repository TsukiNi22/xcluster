#!/usr/bin/env python3
# A command of a session still queued when its xcluster-run ends (the time limit of the shell tool): after 55 s of wait the core keeps its place and runs it itself, with its
# environment; before that it is given up as it always was.
# Usage: tests/tasks/cluster_run_handover.py [path/to/xcluster]   (default: <repository>/xcluster; xcluster-run next to it)
"""A queued xcluster-run that ends while it waits."""
import json
import os
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import time
from typing import Callable
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-handover-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
RUN = os.path.join(os.path.dirname(BIN), "xcluster-run")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log")
failed = False
core = None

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

def start() -> None:
    global core
    core = subprocess.Popen([BIN, "serve", "--no-global", "--restore"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    end = time.time() + 30
    while time.time() < end:
        try:
            ask({"cmd": "hello"})
            return
        except OSError:
            time.sleep(0.2)

def stop() -> None:
    global core
    if core is None:
        return
    core.terminate()
    try:
        core.wait(25)
    except subprocess.TimeoutExpired:
        core.kill()
        core.wait()
    core = None

def wrapper(name: str, command: str) -> subprocess.Popen:
    env = dict(ENV, CLUSTER_RUN_SESSION="g", HANDOVER_MARK=name)
    return subprocess.Popen([RUN, "--name", name, "--class", "custom", "--", "sh", "-c", command], env=env, stdout=subprocess.DEVNULL, stderr=open(f"{T}/{name}.err", "w", encoding="utf-8"),
                            start_new_session=True)

def said(name: str) -> str:
    with open(f"{T}/{name}.err", encoding="utf-8", errors="replace") as f:
        return f.read()

for folder in ("cfg", "data", "run", "cache", "home", "work", "proc", "proc/pressure"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
# a computer of its own: never the load of this one that holds the queue
with open(f"{T}/proc/loadavg", "w", encoding="utf-8") as f:
    f.write("0.10 0.00 0.00 1/100 1\n")
with open(f"{T}/proc/meminfo", "w", encoding="utf-8") as f:
    f.write("MemTotal: 16000000 kB\nMemFree: 8000000 kB\nMemAvailable: 12000000 kB\nSwapTotal: 2000000 kB\nSwapFree: 2000000 kB\n")
with open(f"{T}/proc/cpuinfo", "w", encoding="utf-8") as f:
    f.write("".join(f"processor\t: {i}\nmodel name\t: Fake CPU\n\n" for i in range(4)))
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[orchestrator]\nenabled = true\nmax_jobs = 1\nreserved_ram_mb = 1000\nproc_dir = "{T}/proc"\n[commands]\nclaude = "{FAKE}"\n')

def job(name: str) -> dict:
    jobs = (ask({"cmd": "job_list", "state": "all"}).get("data") or {}).get("jobs", [])
    return next((j for j in jobs if j.get("name") == name), {})

def until(test: Callable[[], bool], seconds: float) -> bool:
    end = time.time() + seconds
    while time.time() < end and not test():
        time.sleep(0.5)
    return test()

blocker = None
wrappers = []
try:
    start()
    blocker = wrapper("blocker", "sleep 80")
    time.sleep(2)
    long_one = wrapper("long", f'echo "$HANDOVER_MARK" > {T}/long.ran')
    wrappers.append(long_one)
    short_one = wrapper("short", f"date > {T}/short.ran")
    wrappers.append(short_one)
    time.sleep(5)
    check("said once that it is kept", said("long").count("it stays queued and wakes you") == 1, said("long")[:400])
    for argv in (["ffmpeg", "-hide_banner", "-encoders"], ["magick", "-list", "format"], ["ctest", "--test-dir", "b", "-N"]):
        reply = ask({"cmd": "job_run", "shim": True, "argv": argv, "command": " ".join(argv), "session": "g"})
        check("never queued: " + " ".join(argv), bool(reply.get("unmanaged")), json.dumps(reply)[:200])
    started = time.time()
    subprocess.run([RUN, "--short", "--class", "custom", "--", "sh", "-c", f"date > {T}/lane.ran"], env=ENV, check=False, timeout=30,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL)
    check("a short one does not wait for the slot", os.path.exists(f"{T}/lane.ran") and time.time() - started < 20, f"{time.time() - started:.1f} s")
    short_one.terminate()
    check("given up before 55 s", until(lambda: job("short").get("state") == "killed", 10), json.dumps(job("short"))[:300])
    time.sleep(52)
    long_one.terminate()
    time.sleep(3)
    check("kept after 55 s", job("long").get("state") in ("queued", "running"), json.dumps(job("long"))[:300])
    check("run at its turn", until(lambda: os.path.exists(f"{T}/long.ran") and os.path.getsize(f"{T}/long.ran") > 0, 60))
    with open(f"{T}/long.ran", encoding="utf-8") as f:
        check("the environment of its wrapper", f.read().strip() == "long")
    check("ends done", until(lambda: job("long").get("state") == "done", 10), json.dumps(job("long"))[:300])
    check("the one given up never ran", not os.path.exists(f"{T}/short.ran"))
finally:
    stop()
    for one in [blocker, *wrappers]:
        if one is not None:
            try:
                os.killpg(one.pid, signal.SIGTERM)
            except OSError:
                pass
    stop_instance(T)
    shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if failed else 0)
