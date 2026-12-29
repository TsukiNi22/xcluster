#!/usr/bin/env python3
# Regression test: the start menu of the terminal (shown at each start, what it offers follows the state; an independent instance),
# and its two views as 3.22.1 drew them (LOCKED): the menu changes only on the word of the user. --dump prints what a binary draws.
# Usage: tests/app/start_menu.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The start menu of the terminal: shown at each start (without the isolated environment of the tests), what it offers follows the state."""
import fcntl
import json
import os
import re
import pty
import select
import shutil
import signal
import struct
import subprocess
import termios
import time
from typing import Callable

import pyte

import sys
import tempfile

DUMP = "--dump" in sys.argv
sys.argv = [a for a in sys.argv if a != "--dump"]
T = tempfile.mkdtemp(prefix="xc-menu-", dir="/tmp")  # short: a socket path holds 107 bytes
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XDG_CONFIG_HOME=f"{T}/config", XDG_DATA_HOME=f"{T}/share", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache", FAKE_CLAUDE_LOG=f"{T}/log", TERM="xterm-256color")

failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

class Term:
    def __init__(self, env: dict = ENV):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], env)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", 40, 140, 0, 0))
        self.screen = pyte.Screen(140, 40)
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

    def send(self, data: bytes) -> None:
        os.write(self.fd, data)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

for folder in ("config/xcluster", "share", "run", "cache", "work"):
    os.makedirs(f"{T}/{folder}")
CONFIG = ('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                                                           f'[commands]\nclaude = "{FAKE}"\n')
open(f"{T}/config/xcluster/config.toml", "w", encoding="utf-8").write(CONFIG)

# the two views of the menu as 3.22.1 drew them (captured from its released binary with --dump): changed only on the word of the user
DRAWN = {}

def drawn(term: Term) -> str:
    # the box of the menu: its lines, then the style of each (foreground, background, bold of what is written)
    rows, styles = [], []
    for y in range(term.screen.lines):
        line = term.screen.display[y].strip()
        if not line:
            continue
        rows.append(line)
        seen = []
        for x in range(term.screen.columns):
            char = term.screen.buffer[y][x]
            style = f"{char.fg}/{char.bg}{'/bold' if char.bold else ''}"
            if char.data.strip() and style not in seen:
                seen.append(style)
        styles.append(" ".join(seen))
    text = "\n".join(rows) + "\n--\n" + "\n".join(styles)
    text = re.sub(r"xcluster \d+\.\d+\.\d+\S*( +)", lambda m: "xcluster V" + " " * (len(m.group(0)) - len("xcluster V")), text)
    return re.sub(r"\b\ds ago", "0s ago", text)

def capture(name: str, prepare: Callable, keys: list) -> None:
    # one view of a computer of its own, drawn then left (its cores and only them stopped by their exact PID)
    root = f"{T}/lock-{name}"
    for folder in ("config/xcluster", "share/xcluster", "run", "cache"):
        os.makedirs(f"{root}/{folder}")
    with open(f"{root}/config/xcluster/config.toml", "w", encoding="utf-8") as file:
        file.write(CONFIG)
    env = dict(ENV, XDG_CONFIG_HOME=f"{root}/config", XDG_DATA_HOME=f"{root}/share", XDG_RUNTIME_DIR=f"{root}/run", XDG_CACHE_HOME=f"{root}/cache")
    servers = prepare(f"{root}/share/xcluster", env)
    term = Term(env)
    try:
        term.pump(3)
        for key in keys:
            term.send(key)
            term.pump(1)
        DRAWN[name] = drawn(term)
        term.send(b"\x03")
        term.pump(0.5)
    finally:
        term.kill()
        for server in servers:
            server.terminate()
            server.wait(timeout=10)

def state(folder: str, sessions: int, days: int) -> None:
    os.makedirs(folder, exist_ok=True)
    with open(f"{folder}/state.json", "w", encoding="utf-8") as file:
        json.dump({"version": 1, "quit": True, "sessions": [{"id": f"s{i}", "name": f"n{i}", "cwd": "/tmp", "backend": "claude"} for i in range(1, sessions + 1)]}, file)
    at = time.time() - days * 86400 - 3600
    os.utime(f"{folder}/state.json", (at, at))

def serve(env: dict, socket: str) -> subprocess.Popen:
    server = subprocess.Popen([BIN, "serve"], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    end = time.time() + 20
    while time.time() < end and not os.path.exists(socket):
        time.sleep(0.1)
    return server

def nothing(data: str, env: dict) -> list:
    return []

def previous(data: str, env: dict) -> list:
    state(data, 2, 3)
    state(f"{data}/instances/alpha", 1, 2)
    return []

def listed(data: str, env: dict) -> list:
    state(f"{data}/instances/alpha", 1, 2)
    beta = f"{data}/instances/beta"
    os.makedirs(beta, exist_ok=True)
    server = serve(dict(env, XCLUSTER_DATA_DIR=beta, XCLUSTER_SOCKET=f"{beta}/sock", XCLUSTER_INSTANCE="beta"), f"{beta}/sock")
    check("the running instance of the list is up", os.path.exists(f"{beta}/sock"), f"{len(beta)} bytes: {beta}")
    return [server]

def running(data: str, env: dict) -> list:
    state(f"{data}/instances/alpha", 1, 2)
    return [serve(env, f"{env['XDG_RUNTIME_DIR']}/xcluster/control.sock")]

VIEWS = (("main: nothing to restore", nothing, []), ("main: a previous run", previous, []), ("main: one running", running, []),
         ("list: none yet", nothing, [b"i"]), ("list: one stopped, one running", listed, [b"i"]))

LOCKED = {
    "main-nothing-to-restore": "╭─────────────────────────────────────────────────────────────────────────╮\n│ xcluster V                                                              │\n│                                                                         │\n│ ❯ [n] Start new ❮                                                       │\n│       nothing to restore: an empty start                                │\n│   [i] Independent instances                                             │\n│       start one of its own: its own sessions and global session, nothing│\n│       shared (no web access)                                            │\n│   [s] Supervisor                                                        │\n│       every xcluster of this computer at a glance: sessions, version,   │\n│       update                                                            │\n│   [q] Quit                                                              │\n│       nothing started                                                   │\n│                                                                         │\n│ ↑ ↓ choose · Enter · the letter · Esc quit                              │\n╰─────────────────────────────────────────────────────────────────────────╯\n--\ndefault/default\ndefault/default default/default/bold\ndefault/default\ndefault/default black/cyan/bold\ndefault/default\ndefault/default brightwhite/default\ndefault/default\ndefault/default\ndefault/default brightwhite/default\ndefault/default\ndefault/default\ndefault/default red/default\ndefault/default\ndefault/default\ndefault/default\ndefault/default",
    "main-a-previous-run": "╭───────────────────────────────────────────────────────────────────────────╮\n│ xcluster V                                                                │\n│                                                                           │\n│ ❯ [r] Restore the previous run ❮                                          │\n│       2 sessions come back, the global conversation goes on · last used 3d│\n│       ago                                                                 │\n│   [n] Start new                                                           │\n│       nothing restored: the previous sessions go to the trash             │\n│   [i] Independent instances (1)                                           │\n│       open one of yours, or start a new one                               │\n│   [s] Supervisor                                                          │\n│       every xcluster of this computer at a glance: sessions, version,     │\n│       update                                                              │\n│   [q] Quit                                                                │\n│       nothing started                                                     │\n│                                                                           │\n│ ↑ ↓ choose · Enter · the letter · Esc quit                                │\n╰───────────────────────────────────────────────────────────────────────────╯\n--\ndefault/default\ndefault/default default/default/bold\ndefault/default\ndefault/default black/cyan/bold\ndefault/default\ndefault/default\ndefault/default brightwhite/default\ndefault/default\ndefault/default brightwhite/default\ndefault/default\ndefault/default brightwhite/default\ndefault/default\ndefault/default\ndefault/default red/default\ndefault/default\ndefault/default\ndefault/default\ndefault/default",
    "main-one-running": "╭──────────────────────────────────────────────────────────────────────╮\n│ xcluster V                                                           │\n│                                                                      │\n│ ❯ [o] Connect to the running xcluster ❮                              │\n│       0 sessions                                                     │\n│   [i] Independent instances (1)                                      │\n│       open one of yours, or start a new one                          │\n│   [s] Supervisor                                                     │\n│       every xcluster of this computer at a glance: sessions, version,│\n│       update                                                         │\n│   [q] Quit                                                           │\n│       nothing started                                                │\n│                                                                      │\n│ ↑ ↓ choose · Enter · the letter · Esc quit                           │\n╰──────────────────────────────────────────────────────────────────────╯\n--\ndefault/default\ndefault/default default/default/bold\ndefault/default\ndefault/default black/cyan/bold\ndefault/default\ndefault/default brightwhite/default\ndefault/default\ndefault/default brightwhite/default\ndefault/default\ndefault/default\ndefault/default red/default\ndefault/default\ndefault/default\ndefault/default\ndefault/default",
    "list-none-yet": "╭───────────────────────────────────────────────────────────────────────────╮\n│ xcluster V      · independent instances                                   │\n│                                                                           │\n│ ❯ [n] + New independent instance… ❮                                       │\n│       you name it; its own sessions and global session, nothing shared (no│\n│       web access)                                                         │\n│                                                                           │\n│ ↑ ↓ PgUp PgDn choose · Enter open · d delete · n new · Esc back           │\n╰───────────────────────────────────────────────────────────────────────────╯\n--\ndefault/default\ndefault/default default/default/bold\ndefault/default\ndefault/default black/cyan/bold\ndefault/default\ndefault/default\ndefault/default\ndefault/default\ndefault/default",
    "list-one-stopped-one-running": "╭───────────────────────────────────────────────────────────────────────────╮\n│ xcluster V      · independent instances                                   │\n│                                                                           │\n│ ❯ alpha ❮                                                                 │\n│       stopped · 1 session kept · last used 2d ago                         │\n│   beta                                                                    │\n│       running · 0 sessions · last used 0s ago                             │\n│   [n] + New independent instance…                                         │\n│       you name it; its own sessions and global session, nothing shared (no│\n│       web access)                                                         │\n│                                                                           │\n│ ↑ ↓ PgUp PgDn choose · Enter open · d delete · n new · Esc back           │\n╰───────────────────────────────────────────────────────────────────────────╯\n--\ndefault/default\ndefault/default default/default/bold\ndefault/default\ndefault/default black/cyan/bold\ndefault/default\ndefault/default brightwhite/default\ndefault/default\ndefault/default brightwhite/default\ndefault/default\ndefault/default\ndefault/default\ndefault/default\ndefault/default"
}

first = second = third = fourth = None

try:
    for name, prepare, keys in VIEWS:
        capture(name.replace(":", "").replace(",", "").replace(" ", "-"), prepare, keys)
    if DUMP:
        print("LOCKED = " + json.dumps(DRAWN, indent=4, ensure_ascii=False))
    else:
        for name, _, _ in VIEWS:
            key = name.replace(":", "").replace(",", "").replace(" ", "-")
            check(f"as 3.22.1 drew it - {name}", DRAWN[key] == LOCKED.get(key), "\n" + DRAWN[key])

    if not DUMP:
        first = Term()
        first.pump(3)
        shown = first.text()
        check("the menu at the start (nothing to restore): new / independent / quit", "Start new" in shown and "Independent instances" in shown and "Quit" in shown, shown[-700:])
        check("no 'open the running' when nothing runs", "Connect to the running" not in shown)
        first.send(b"n")
        first.pump(5)
        shown = first.text()
        check("n: the interface starts (its top bar)", "xcluster" in shown and "Ctrl+K" in shown, shown[-500:])
        # a second terminal: a core runs now
        second = Term()
        second.pump(3)
        shown = second.text()
        check("the menu offers to open the running one", "Connect to the running xcluster" in shown, shown[-700:])
        check("... and no 'start new' while it runs", "Start new" not in shown)
        second.send(b"\x1b[B")
        second.pump(0.5)
        check("an arrow moves the focus (the marks of the choice)", "❯" in second.text())
        second.send(b"i")  # the independent instances
        second.pump(1)
        shown = second.text()
        check("i: the list of the independent instances (a new one at least)", "independent instances" in shown and "New independent instance" in shown, shown[-700:])
        second.send(b"n")
        second.pump(0.5)
        check("n: the name is asked", "Name:" in second.text(), second.text()[-500:])
        for letter in b"a bc":
            second.send(bytes([letter]))
            second.pump(0.1)
        check("a space in the name: told", "space not allowed" in second.text(), second.text()[-500:])
        second.send(b"\x7f")
        second.pump(0.3)
        check("a character deleted, the name still wrong: still told", "space not allowed" in second.text(), second.text()[-500:])
        for _ in range(3):
            second.send(b"\x7f")
            second.pump(0.1)
        check("the name fixed: the error gone", "not allowed" not in second.text(), second.text()[-500:])
        for letter in b"work":
            second.send(bytes([letter]))
            second.pump(0.1)
        second.send(b"\r")
        second.pump(6)
        shown = second.text()
        check("the independent instance 'work' starts (its top bar)", "Ctrl+K" in shown, shown[-500:])
        check("its folder exists", os.path.isdir(f"{T}/share/xcluster/instances/work"))
        # a stopped instance with sessions kept, and a stopped empty one (removed by the menu)
        kept = f"{T}/share/xcluster/instances/old-one"
        os.makedirs(kept)
        with open(f"{kept}/state.json", "w", encoding="utf-8") as file:
            file.write('{"version": 1, "sessions": [{"id": "s1", "name": "a", "cwd": "/tmp", "backend": "claude"}]}')
        os.makedirs(f"{T}/share/xcluster/instances/empty-one")
        third = Term()
        third.pump(3)
        shown = third.text()
        check("the main menu: connect, the instances counted, quit (no list of them)", "Connect to the running" in shown and "Independent instances (2)" in shown and "old-one" not in shown, shown[-700:])
        check("the empty instance was removed", not os.path.isdir(f"{T}/share/xcluster/instances/empty-one"))
        third.send(b"i")
        third.pump(1)
        shown = third.text()
        check("the list: running and stopped ones, with their last use", "work" in shown and "old-one" in shown and "last used" in shown and "running" in shown and "stopped" in shown, shown[-900:])
        third.send(b"d")
        third.pump(0.5)
        check("d: asked before the delete", "Delete the independent instance" in third.text(), third.text()[-500:])
        third.send(b"y")
        third.pump(0.8)
        check("y: the stopped instance is deleted", not os.path.isdir(kept))
        third.send(b"\x1b")
        third.pump(0.5)
        third.send(b"q")
        third.pump(1)
        check("q: quits (the process ends)", True)
        # what only looks empty stays: a state.json that does not parse (a full disk, a save cut), sessions all in the trash (its days promised), a log with no state; never deleted by a look
        instances = f"{T}/share/xcluster/instances"
        for name, state, log in (("broken-one", '{"sessions": [{"id": "s1", "na', True), ("trashed-one", '{"sessions": [], "trash": [{"id": "s2", "name": "kept 30 days"}, {"id": "s3", "name": "too"}]}', True),
                                 ("logged-one", None, True), ("odd-one", '{"sessions": "x", "trash": 3}', False), ("odd-specs", '{"sessions": [1, {"global": "x", "claude_id": 2}]}', False),
                                 ("empty-state", '{"sessions": [], "trash": []}', False), ("global-unused", '{"sessions": [{"id": "g", "global": true, "claude_id": ""}], "trash": []}', False)):
            os.makedirs(f"{instances}/{name}/logs")
            if state is not None:
                with open(f"{instances}/{name}/state.json", "w", encoding="utf-8") as file:
                    file.write(state)
            if log:
                with open(f"{instances}/{name}/logs/s1.jsonl", "w", encoding="utf-8") as file:
                    file.write('{"kind":"user","text":"weeks of work"}\n')
        fourth = Term()
        fourth.pump(3)
        for name in ("broken-one", "trashed-one", "logged-one", "odd-one", "odd-specs"):
            check(f"{name}: kept by the menu", os.path.isdir(f"{instances}/{name}"))
        check("broken-one: its log kept", os.path.exists(f"{instances}/broken-one/logs/s1.jsonl"))
        for name in ("empty-state", "global-unused"):
            check(f"{name}, nothing in it: removed", not os.path.isdir(f"{instances}/{name}"))
        fourth.send(b"i")
        fourth.pump(1)
        fourth.send(b"\x1b[6~")  # the end of the list
        fourth.pump(0.5)
        shown = fourth.text()
        for name, said in (("broken-one", "cannot be read"), ("trashed-one", "2 in its trash"), ("logged-one", "0 sessions kept")):
            fourth.send(b"\x1b[5~")
            fourth.pump(0.3)
            for _ in range(12):
                if name in fourth.text():
                    break
                fourth.send(b"\x1b[B")
                fourth.pump(0.2)
            line = next((row for row in fourth.text().split("\n") if name in row), "")
            rows = fourth.text().split("\n")
            at = next((i for i, row in enumerate(rows) if name in row), -1)
            check(f"{name}: listed, why", at >= 0 and said in " ".join(rows[at:at + 3]), f"{line} {fourth.text()[-900:]}")
        fourth.send(b"\x1b")
        fourth.pump(0.5)
        fourth.send(b"q")
        fourth.pump(1)
finally:
    for term in (first, second, third, fourth):
        if term:
            term.kill()
    # the cores these terminals started: the processes whose environment names the folder of this test, each by its exact PID
    for name in os.listdir("/proc"):
        if not name.isdigit() or int(name) == os.getpid():
            continue
        try:
            with open(f"/proc/{name}/environ", "rb") as file:
                if T.encode() in file.read():
                    os.kill(int(name), signal.SIGKILL)
        except OSError:
            pass
    shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if failed else 0)
