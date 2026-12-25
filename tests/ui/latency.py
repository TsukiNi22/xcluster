#!/usr/bin/env python3
# Key-to-screen latency of the terminal front-end on a long transcript (5000 entries) with a loaded CPU, and its idle CPU.
# Two views: the end of the transcript, then scrolled up until every entry is drawn (the worst case). A key is measured from its
# write to the frame that shows it; the idle CPU is the user + system time of the front-end while nothing happens.
# Usage: tests/ui/latency.py [path/to/xcluster] [--entries N] [--keys N] [--load N] [--p50 MS] [--p95 MS] [--idle PERCENT]
#        (--load: processes spinning during the measure, default the number of cores when the computer is idle, else 0)
"""Typing latency and idle CPU of the terminal front-end."""
import argparse
import fcntl
import json
import os
import pty
import random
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

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PARSER = argparse.ArgumentParser()
PARSER.add_argument("binary", nargs="?", default=os.path.join(ROOT, "..", "xcluster"))
PARSER.add_argument("--entries", type=int, default=5000)
PARSER.add_argument("--keys", type=int, default=200)
PARSER.add_argument("--load", type=int, default=-1)
PARSER.add_argument("--p50", type=float, default=16.0)
PARSER.add_argument("--p95", type=float, default=50.0)
PARSER.add_argument("--idle", type=float, default=2.0)
ARGS = PARSER.parse_args()

T = tempfile.mkdtemp(prefix="xc-latency-")
BIN = ARGS.binary
FAKE = os.path.join(ROOT, "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", TERM="xterm-256color", FAKE_CLAUDE_LOG=f"{T}/fake.log", XC_NO_TRANSLATE="1")
ROWS, COLUMNS = 50, 160
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail else ""), flush=True)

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

def serve(*extra: str) -> subprocess.Popen:
    core = subprocess.Popen([BIN, "serve", "--no-global", *extra], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(600):
        if os.path.exists(f"{T}/sock"):
            try:
                ask({"cmd": "hello"})
                return core
            except OSError:
                pass
        time.sleep(0.1)
    return core

def stop(core: subprocess.Popen) -> None:
    core.terminate()
    try:
        core.wait(30)
    except subprocess.TimeoutExpired:
        core.kill()

class Term:
    def __init__(self) -> None:
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], ENV)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLUMNS, 0, 0))
        self.screen = pyte.Screen(COLUMNS, ROWS)
        self.stream = pyte.ByteStream(self.screen)

    def read(self, sec: float) -> bytes:
        if not select.select([self.fd], [], [], sec)[0]:
            return b""
        try:
            return os.read(self.fd, 1 << 20)
        except OSError:
            return b""

    def pump(self, sec: float) -> None:
        end = time.monotonic() + sec
        while time.monotonic() < end:
            self.stream.feed(self.read(0.05))

    def text(self) -> str:
        return "\n".join(line.rstrip() for line in self.screen.display)

    def send(self, data: bytes, wait: float = 0.5) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
            os.waitpid(self.pid, 0)
        except OSError:
            pass

def cpu_seconds(pid: int) -> float:
    with open(f"/proc/{pid}/stat", encoding="ascii") as stat:
        fields = stat.read().rsplit(")", 1)[1].split()
    return (int(fields[11]) + int(fields[12])) / os.sysconf("SC_CLK_TCK")

def entry(i: int) -> tuple:
    # a mix like a real long session: prompts, answers (markdown, code, a table), tools and their results, a path now and then
    kind = i % 10
    if kind == 0:
        return 0, f"prompt {i}: check the module number {i} and tell me what is wrong in it, then fix it"
    if kind in (1, 5):
        return 1, (f"## Step {i}\n\nI read the file `src/module_{i}.cpp` and found **two** problems:\n\n- the index is checked after its use\n"
                   f"- the lock is held during the write\n\n```cpp\nfor (std::size_t k = 0; k < size; ++k)\n    total += values[k]; // {i}\n```\n\n"
                   f"| file | lines | state |\n|---|---|---|\n| a_{i}.cpp | 12 | fixed |\n| b_{i}.cpp | 40 | left |\n")
    if kind == 2:
        return 2, f"The user wants module {i} checked. I will read it, then look at the callers before changing anything."
    if kind in (3, 6, 8):
        return 3, f"grep -rn 'module_{i}' src include tests --include=*.cpp --include=*.hpp"
    if kind in (4, 7, 9):
        return 4, "\n".join(f"src/module_{i}.cpp:{n}: const int value_{n} = compute(input, {n});" for n in range(8))
    return 5, f"note {i}"

def write_log(sid: str, count: int) -> None:
    with open(f"{T}/data/logs/{sid}.jsonl", "a", encoding="utf-8") as log:
        for i in range(count):
            kind, text = entry(i)
            tool = "Bash" if kind == 3 else ""
            log.write(json.dumps({"time": 1700000000 + i, "kind": kind, "text": text, "tool": tool, "origin": ""}) + "\n")
        log.write(json.dumps({"time": 1700000000 + count, "kind": 1, "text": "END-OF-LOG", "tool": "", "origin": ""}) + "\n")

def keys_latency(term: Term, count: int) -> list:
    # one key at a time, at typing speed: from its write to the frame that shows the text typed so far
    letters = "bcdfghjklmnpqrstvwxz"
    times = []
    typed = ""
    for _ in range(count):
        if len(typed) >= 60:
            term.send(b"\x7f" * len(typed), 1.0)
            typed = ""
        letter = random.choice(letters)
        typed += letter
        expected = ("Zq" + typed).encode() if len(typed) > 1 else b""
        if len(typed) == 1:
            term.send(("Zq" + typed).encode(), 0.5)
            continue
        while term.read(0):  # frames pending before the key (a timer): never counted as its answer
            pass
        begin = time.monotonic()
        os.write(term.fd, letter.encode())
        seen = b""
        while expected not in seen and time.monotonic() - begin < 5:
            seen += term.read(0.001)
        times.append((time.monotonic() - begin) * 1000)
        term.stream.feed(seen)
        time.sleep(random.uniform(0.02, 0.08))
    term.send(b"\x7f" * (len(typed) + 2), 1.0)
    return times

def percentile(values: list, p: float) -> float:
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(p / 100 * len(ordered)))] if ordered else float("inf")

def measure(term: Term, view: str) -> None:
    load = ARGS.load if ARGS.load >= 0 else (0 if os.getloadavg()[0] >= (os.cpu_count() or 1) else os.cpu_count() or 1)
    burners = [subprocess.Popen([sys.executable, "-I", "-c", "while True: pass"]) for _ in range(load)]
    try:
        time.sleep(0.5)
        times = keys_latency(term, ARGS.keys)
    finally:
        for burner in burners:
            burner.kill()
            burner.wait()
    p50, p95 = percentile(times, 50), percentile(times, 95)
    detail = f"p50 {p50:.1f} ms, p95 {p95:.1f} ms, max {max(times):.1f} ms, {len(times)} keys, load {os.getloadavg()[0]:.0f}"
    check(f"{view}: key to screen", p50 <= ARGS.p50 and p95 <= ARGS.p95, detail)
    term.pump(3)
    before = cpu_seconds(term.pid)
    term.pump(20)
    used = 100 * (cpu_seconds(term.pid) - before) / 20
    check(f"{view}: idle front-end", used <= ARGS.idle, f"{used:.2f}% of a core")

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n'
                 '[usage]\naccount = false\n[sessions]\nmemory_mb = 256\nmemory_total_mb = 512\ntranscript_limit_mb = 0\n'
                 f'[commands]\nclaude = "{FAKE}"\n')
core = serve()
term = None
try:
    sid = (ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "long"}).get("data") or {}).get("id", "s1")
    time.sleep(2)
    stop(core)
    write_log(sid, ARGS.entries)
    core = serve("--restore")
    time.sleep(3)
    term = Term()
    term.pump(5)
    if "asked again at the next start" in term.text():
        term.send(b"n", 1.5)
    for _ in range(4):
        if "END-OF-LOG" in term.text():
            break
        term.send(b"\x1bn", 2.0)  # Alt+N: the next session
    check("the long session shown", "END-OF-LOG" in term.text(), term.text()[-600:] if "END-OF-LOG" not in term.text() else "")
    term.pump(3)
    measure(term, "end of the transcript")
    deadline = time.monotonic() + 240
    while "prompt 0:" not in term.text() and time.monotonic() < deadline:
        term.send(b"\x1b[5~" * 60, 0.3)  # PageUp: its older entries drawn (and read), up to the first one
    check("scrolled up to the first entry", "prompt 0:" in term.text(), term.text()[-600:] if "prompt 0:" not in term.text() else "")
    term.pump(3)
    measure(term, "every entry drawn")
finally:
    if term:
        term.kill()
    stop(core)
sys.exit(1 if failed else 0)
