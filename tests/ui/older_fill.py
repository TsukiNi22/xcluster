#!/usr/bin/env python3
# A transcript never left almost empty by its memory budget: with [sessions] memory_mb = 1, a few heavy entries (file cards and their
# pictures) at its end no longer push every entry before them out of memory - its last 60 entries stay while under 8 MB -, and a terminal
# whose transcript is too short to fill its view reads its older entries at once (no scrolling up needed).
# Usage: tests/ui/older_fill.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The transcripts kept on screen past a budget eaten by heavy entries."""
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
import typing

import pyte
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-olderfill-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
# under a sanitizer (XC_SANITIZED) the terminal is several times slower: fewer and smaller heavy cards, still past the 8 MB kept
# and still more than the view needs
HEAVY, WEIGHT = (14, 1_100_000) if os.environ.get("XC_SANITIZED") else (20, 1_200_000)
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", TERM="xterm-256color", FAKE_CLAUDE_LOG=f"{T}/fake.log")
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(20)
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
    for _ in range(600): # a minute: a loaded computer or a build with sanitizers restores a long log slowly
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
        core.wait(20)
    except subprocess.TimeoutExpired:
        core.kill()

def until(ready: "typing.Callable[[], bool]", sec: float = 60) -> None:
    end = time.time() + sec
    while not ready() and time.time() < end:
        time.sleep(0.2)

def state(sid: str) -> str:
    return next((s.get("state", "") for s in ask({"cmd": "list"}).get("data") or [] if s.get("id") == sid), "")

def in_memory(sid: str) -> int:
    return (ask({"cmd": "transcript", "session": sid, "from": 0, "count": 1}).get("data") or {}).get("total", -1)

class Term:
    def __init__(self) -> None:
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

    def until(self, ready: "typing.Callable[[], bool]", sec: float) -> bool:
        """Read the screen until ready() holds (a slow machine: the CI), sec at most."""
        end = time.time() + sec
        while not ready() and time.time() < end:
            self.pump(0.2)
        return ready()

    def settled(self, quiet: float = 1.5, sec: float = 60) -> None:
        """Read until the screen shows something and stopped changing for quiet seconds (sec at most)."""
        end = time.time() + sec
        shown, since = self.text(), time.time()
        while time.time() < end and (not shown.strip() or time.time() - since < quiet):
            self.pump(0.2)
            if self.text() != shown:
                shown, since = self.text(), time.time()

    def send(self, data: bytes, wait: float = 0.5) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def card(i: int, size: int) -> str:
    # a file card with that many bytes held in memory: in "note", which no display leaves in the log (a "preview" is)
    return json.dumps({"type": "file", "id": f"d{i}", "files": [{"name": f"pic{i}.png", "path": f"/nowhere/pic{i}.png", "size": size, "mime": "image/png",
                                                                  "note": "A" * size}]})

def write_log(sid: str, entries: list) -> None:
    with open(f"{T}/data/logs/{sid}.jsonl", "a", encoding="utf-8") as log:
        for i, (kind, text) in enumerate(entries):
            log.write(json.dumps({"time": 1700000000 + i, "kind": kind, "text": text, "tool": "", "origin": ""}) + "\n")

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n'
                 '[usage]\naccount = false\n[sessions]\nmemory_mb = 1\nmemory_total_mb = 100\ntranscript_limit_mb = 0\n'
                 f'[commands]\nclaude = "{FAKE}"\n')
core = serve()
term = None
try:
    mixed = (ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "mixed"}).get("data") or {}).get("id", "s1")
    heavy = (ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "heavy"}).get("data") or {}).get("id", "s2")
    until(lambda: state(mixed) == "idle" and state(heavy) == "idle")
    stop(core)
    # 43 short answers, then two cards of pictures of ~600 KB (together past 1 MB); HEAVY cards of WEIGHT bytes (24 MB, 15 under a sanitizer)
    write_log(mixed, [(1, f"answer {i}") for i in range(43)] + [(7, card(100, 600_000)), (7, card(101, 600_000))])
    write_log(heavy, [(7, card(i, WEIGHT)) for i in range(HEAVY)])
    core = serve("--restore")
    until(lambda: in_memory(mixed) >= 45 and in_memory(heavy) >= 3)
    check("two heavy entries at the end: every entry before them still in memory", in_memory(mixed) == 45, str(in_memory(mixed)))
    kept = in_memory(heavy)
    check("only heavy entries: kept up to 8 MB (a few, not all, not one)", 3 <= kept <= 8, str(kept))
    term = Term()
    term.settled()
    if "asked again at the next start" in term.text():  # the popup of the start (restore / map this computer): no
        term.send(b"n", 1.5)
    for _ in range(4):
        if f"pic{HEAVY - 1}.png" in term.text():
            break
        term.send(b"\x1bn", 0.5)  # Alt+N: the next session
        term.settled()
    count = lambda: sum(1 for n in range(HEAVY) if f" pic{n}.png " in term.text())
    begun = time.time()
    term.until(lambda: count() >= 12, 120)  # its older entries read in the background: a slow machine (the CI, sanitizers) takes longer
    print(f"waited {time.time() - begun:.1f} s for the older entries, {in_memory(heavy)} in memory", flush=True)
    shown = term.text()
    cards = count()
    if cards < 12:  # what the terminal does meanwhile: still busy (a slow build), or idle with its screen not drawn again
        def ticks() -> int:
            with open(f"/proc/{term.pid}/stat", encoding="utf-8") as stat:
                return sum(map(int, stat.read().rsplit(")", 1)[1].split()[11:13]))
        before = ticks()
        term.pump(10)
        print(f"terminal: {(ticks() - before) / os.sysconf('SC_CLK_TCK'):.1f} s of CPU in 10 s, {count()} cards then", flush=True)
        fcntl.ioctl(term.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 49, 160, 0, 0))  # drawn again
        term.screen.resize(49, 160)
        term.pump(15)
        print(f"after a resize: {count()} cards, loading shown: {'loading' in term.text()}", flush=True)
    check("the terminal on the heavy one: its older entries read at once (its view filled with cards)", cards >= 12, f"{cards} cards: " + shown)
    check("      every entry in memory now", in_memory(heavy) == HEAVY, str(in_memory(heavy)))
finally:
    if term:
        term.kill()
    stop(core)
    stop_instance(T)
sys.exit(1 if failed else 0)
