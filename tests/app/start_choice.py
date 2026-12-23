#!/usr/bin/env python3
# Regression test: with independent instances, a bare xcluster asks which one first (the main one preselected), also after an interrupted
# run of the main one; --instance, [ui] start_instance and a headless start never ask.
# Usage: tests/app/start_choice.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""Which instance at a start: the chooser, and the starts that never ask."""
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
    # nothing runs, one independent instance, the main run interrupted (a reboot): asked, never the main one by itself
    home = Home("asked")
    home.state(home.data, "main-session", quit_=False)
    home.instance("studio", autonomous=True)
    term = Term(home)
    term.until("New independent instance")
    shown = term.text()
    check("the chooser before anything starts", "(main) · restore" in shown and "studio" in shown and "New independent instance" in shown, shown[-900:])
    check("... nothing started yet", not home.runs() and not home.runs("studio"))
    check("... the main one first and preselected", any("❯" in row and "(main)" in row for row in shown.split("\n")), shown[-900:])
    check("... each instance: folder, state, autonomous mode, last use", "stopped" in shown and "autonomous on" in shown and "autonomous off" in shown and "last used" in shown
          and "work" in shown, shown[-900:])
    term.send(b"\r")
    check("Enter: the main one, its sessions back", term.until("main-session"), term.text()[-900:])
    check("... the independent one not started", home.runs() and not home.runs("studio"))
    check("... recorded as the last one", home.last() == "main", home.last())
    term.kill()

    # the independent one picked by its number; then a bare start with start_instance = last goes there without asking
    home = Home("picked")
    home.instance("studio")
    term = Term(home)
    term.until("New independent instance")
    term.send(b"1")
    check("1: the independent instance", term.until("studio-session"), term.text()[-900:])
    check("... the main one not started", home.runs("studio") and not home.runs())
    check("... recorded as the last one", home.last() == "studio", home.last())
    term.kill()

    home = Home("last", 'start_instance = "last"\n')
    home.instance("studio")
    with open(f"{home.data}/last-instance", "w", encoding="utf-8") as file:
        file.write("studio\n")
    term = Term(home)
    check("start_instance = last: the one opened last, no question", term.until("studio-session") and not home.runs(), term.text()[-900:])
    term.kill()

    home = Home("main-only-setting", 'start_instance = "main"\n')
    home.instance("studio")
    home.state(home.data, "main-session", quit_=False)
    term = Term(home)
    check("start_instance = main: the main one, no question", term.until("main-session") and not home.runs("studio") and "New independent instance" not in term.text(),
          term.text()[-900:])
    term.kill()

    # only the main one: no chooser (an interrupted run comes back by itself)
    home = Home("alone")
    home.state(home.data, "main-session", quit_=False)
    term = Term(home)
    check("only the main one: no chooser", term.until("main-session") and "New independent instance" not in term.text(), term.text()[-900:])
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
    check("--instance main: the main one, no menu", term.until("main-session") and not home.runs("studio") and "New independent instance" not in term.text(),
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
