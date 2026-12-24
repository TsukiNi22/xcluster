#!/usr/bin/env python3
# Regression test: which instance a start opens: the main one (the menu of the start offers the independent ones), an interrupted run comes back
# by itself, --instance, [ui] start_instance = last and a headless start.
# Usage: tests/app/start_choice.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""Which instance a start opens."""
import fcntl
import json
import os
import pty
import select
import signal
import struct
import subprocess
import sys
import tempfile
import termios
import time

import pyte

BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
ROOT = tempfile.mkdtemp(prefix="xc-choice-")
TERMS = []

failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

class Home:
    # an isolated computer: its own config, data and runtime folders
    def __init__(self, name: str, ui: str = ""):
        self.root = f"{ROOT}/{name}"
        for folder in ("config/xcluster", "share/xcluster", "run", "cache", "work"):
            os.makedirs(f"{self.root}/{folder}")
        with open(f"{self.root}/config/xcluster/config.toml", "w", encoding="utf-8") as file:
            file.write(f'[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n{ui}[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                       f'[commands]\nclaude = "{FAKE}"\n')
        self.data = f"{self.root}/share/xcluster"
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
        self.env.update(XDG_CONFIG_HOME=f"{self.root}/config", XDG_DATA_HOME=f"{self.root}/share", XDG_RUNTIME_DIR=f"{self.root}/run",
                        XDG_CACHE_HOME=f"{self.root}/cache", FAKE_CLAUDE_LOG=f"{self.root}/log", TERM="xterm-256color")

    def state(self, folder: str, name: str, quit_: bool = True) -> None:
        os.makedirs(folder, exist_ok=True)
        with open(f"{folder}/state.json", "w", encoding="utf-8") as file:
            json.dump({"version": 1, "quit": quit_, "sessions": [{"id": "s1", "name": name, "cwd": f"{self.root}/work", "backend": "claude"}]}, file)

    def instance(self, name: str, autonomous: bool = False) -> None:
        folder = f"{self.data}/instances/{name}"
        self.state(folder, f"{name}-session")
        if autonomous:
            with open(f"{folder}/autonome.json", "w", encoding="utf-8") as file:
                json.dump({"on": True}, file)

    def runs(self, name: str = "main") -> bool:
        return os.path.exists(f"{self.root}/run/xcluster/control.sock" if name == "main" else f"{self.data}/instances/{name}/sock")

    def last(self) -> str:
        try:
            with open(f"{self.data}/last-instance", encoding="utf-8") as file:
                return file.read().strip()
        except OSError:
            return ""

class Term:
    def __init__(self, home: Home, *args: str):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty", *args], home.env)
        TERMS.append(self)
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

    def until(self, needle: str, sec: float = 20) -> bool:
        end = time.time() + sec
        while time.time() < end and needle not in self.text():
            self.pump(0.3)
        return needle in self.text()

    def text(self) -> str:
        return "\n".join(line.rstrip() for line in self.screen.display)

    def send(self, data: bytes) -> None:
        os.write(self.fd, data)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def left_overs() -> list:
    # the cores started by these terminals: the processes whose environment names the folder of this test
    found = []
    for name in os.listdir("/proc"):
        if not name.isdigit() or int(name) == os.getpid():
            continue
        try:
            with open(f"/proc/{name}/environ", "rb") as file:
                if ROOT.encode() in file.read():
                    found.append(int(name))
        except OSError:
            pass
    return found

server = None
try:
    # one independent instance, the main run interrupted (a reboot): its sessions come back by themselves, nothing asked
    home = Home("interrupted")
    home.state(home.data, "main-session", quit_=False)
    home.instance("studio")
    term = Term(home)
    check("an interrupted run: restored by itself, no menu", term.until("main-session") and "Independent instances" not in term.text() and not home.runs("studio"),
          term.text()[-900:])
    check("... recorded as the last one", home.last() == "main", home.last())
    term.kill()

    # the main menu first; the independent one from its list; recorded as the last one
    home = Home("picked")
    home.instance("studio")
    term = Term(home)
    check("the main menu first, no instance asked before it", term.until("Independent instances (1)") and "studio" not in term.text(), term.text()[-900:])
    check("... nothing started yet", not home.runs() and not home.runs("studio"))
    term.send(b"i")
    term.until("New independent instance")
    term.send(b"\r")
    check("i then Enter: the independent instance", term.until("studio-session"), term.text()[-900:])
    check("... the main one not started", home.runs("studio") and not home.runs())
    check("... recorded as the last one", home.last() == "studio", home.last())
    term.kill()

    # start_instance = last (opt-in): a bare start goes there without asking
    home = Home("last", 'start_instance = "last"\n')
    home.instance("studio")
    with open(f"{home.data}/last-instance", "w", encoding="utf-8") as file:
        file.write("studio\n")
    term = Term(home)
    check("start_instance = last: the one opened last, no question", term.until("studio-session") and not home.runs(), term.text()[-900:])
    term.kill()

    # "ask" of 3.23 in a config: the default, the menu of the start
    home = Home("asked-setting", 'start_instance = "ask"\n')
    home.instance("studio")
    term = Term(home)
    check('start_instance = "ask" of an older config: the menu of the start', term.until("Independent instances (1)") and not home.runs() and not home.runs("studio"),
          term.text()[-900:])
    term.kill()

    # an instance named: no menu at all
    home = Home("named")
    home.instance("studio")
    home.state(home.data, "main-session")
    term = Term(home, "--instance", "studio")
    check("--instance studio: that one, no menu", term.until("studio-session") and not home.runs(), term.text()[-900:])
    term.kill()
    home = Home("named-main")
    home.instance("studio")
    home.state(home.data, "main-session", quit_=False)
    term = Term(home, "--instance", "main")
    check("--instance main: the main one, no menu", term.until("main-session") and not home.runs("studio") and "Independent instances" not in term.text(),
          term.text()[-900:])
    term.kill()

    # without a terminal: never asked, the main one
    home = Home("headless")
    home.instance("studio")
    server = subprocess.Popen([BIN, "serve"], env=home.env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    end = time.time() + 20
    while time.time() < end and not home.runs():
        time.sleep(0.1)
    check("no terminal (serve): the main one, nothing asked", home.runs() and not home.runs("studio"))
finally:
    for term in TERMS:
        term.kill()
    if server is not None:
        server.terminate()
    time.sleep(1)
    for pid in left_overs():
        try:
            os.kill(pid, signal.SIGTERM)
        except OSError:
            pass
    subprocess.run(["rm", "-rf", ROOT], check=False)
sys.exit(1 if failed else 0)
