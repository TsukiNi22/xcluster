#!/usr/bin/env python3
# The modes of the prompt, one render per state: nothing, /, /cd, /cd ~/x, a skill, a path, ! and : - its sign, its label before the target, the
# name of a /command in its colour, its arguments dimmed after it; Backspace leaves a mode. The same states given to the web page's own modeOf
# (templates/web.html: the browser and the phone), run by node when it is there.
# Usage: tests/ui/prompt_modes.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""Each mode of the prompt drawn."""
import fcntl
import json
import os
import pty
import re
import select
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import termios
import time

import pyte

COLUMNS, LINES = 160, 50
T = tempfile.mkdtemp(prefix="xc-promptmodes-")
HERE = os.path.dirname(os.path.abspath(__file__))
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "xcluster")
FAKE = os.path.join(HERE, "..", "harness", "fake_claude.py")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", FAKE_CLAUDE_SKILLS="review",
           FAKE_CLAUDE_COMMANDS="review,context,compact", XCLUSTER_TEST="1", TERM="xterm-256color")
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(10)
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

class Term:
    """xcluster --tty in a pseudo terminal, its screen read by pyte."""

    def __init__(self) -> None:
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(BIN, [BIN, "--tty"], ENV)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", LINES, COLUMNS, 0, 0))
        self.screen = pyte.Screen(COLUMNS, LINES)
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

    def send(self, data: bytes, wait: float = 0.8) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def prompt(self, sid: str) -> tuple[int, str]:
        """The first line of the prompt (the last one holding its target): its row and its text."""
        for y in range(LINES - 1, -1, -1):
            line = self.screen.display[y]
            if f"to {sid} " in line or "shell in " in line or "command (:help)" in line:
                return y, line
        return 0, ""

    def cell(self, y: int, x: int) -> pyte.screens.Char:
        return self.screen.buffer[y][x]

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
        except OSError:
            pass

def render(term: Term, sid: str, typed: str) -> tuple[int, str]:
    term.send(b"\x15", 0.4)  # Ctrl+U: the prompt emptied
    if typed:
        term.send(typed.encode(), 1.2)
    return term.prompt(sid)

def terminal(term: Term, sid: str) -> None:
    label = re.compile(rf"command\s+to {sid}")

    y, row = render(term, sid, "")
    check("none: the plain prompt", " › " in row and label.search(row) is None, term.text()[-900:])

    term.send(b"\x15", 0.4)
    before = term.text()  # what is on the screen when the text is typed: a popup there would take its first letter
    term.send(b"hello", 1.2)
    y, row = term.prompt(sid)
    check("     a text: the plain prompt", " › hello" in row and label.search(row) is None, f"row: {row}\n--- before typing:\n{before}\n--- after:\n{term.text()}")

    y, row = render(term, sid, "/")
    check("/: its sign, the label command", " / /" in row and label.search(row) is not None and "0 tok" not in row, term.text()[-900:])

    y, row = render(term, sid, "/cd")
    check("/cd: the label of a local command", " / /cd" in row and re.search(rf"command · local · 0 tok\s+to {sid}", row) is not None, term.text()[-900:])
    check("     its argument after it", "<folder>" in row, row)
    x = row.find(" / /cd")
    if x >= 0:
        sign, name = term.cell(y, x + 1), term.cell(y, x + 3)
        check("     the name in the colour of the sign, bold", name.fg == sign.fg and name.bold, f"sign {sign.fg}, name {name.fg}, bold {name.bold}")

    y, row = render(term, sid, "/cd ~/x")
    check("/cd ~/x: the same label, no hint left", " / /cd ~/x" in row and "command · local · 0 tok" in row and "<folder>" not in row, term.text()[-900:])
    x = row.find(" / /cd ~/x")
    if x >= 0:
        check("     its argument not in the colour of the name", term.cell(y, x + 7).fg != term.cell(y, x + 3).fg, term.cell(y, x + 7).fg)

    y, row = render(term, sid, "/compact")
    check("/compact (the agent's, the model writes it): tokens", " / /compact" in row and re.search(rf"tokens\s+to {sid}", row) is not None, term.text()[-900:])

    y, row = render(term, sid, "/review")
    check("a skill: the plain prompt", " › /review" in row and label.search(row) is None and "0 tok" not in row, term.text()[-900:])

    y, row = render(term, sid, "/home/x")
    check("a path: the plain prompt", " › /home/x" in row and label.search(row) is None and "0 tok" not in row, term.text()[-900:])

    y, row = render(term, sid, "!ls")
    check("!: the shell, as before", " $ !ls" in row and "shell in " in row, term.text()[-900:])

    y, row = render(term, sid, ":w")
    check(":: a command of xcluster, as before", " : :w" in row and "command (:help)" in row, term.text()[-900:])

    y, row = render(term, sid, "/")
    term.send(b"\x7f", 1.0)  # Backspace
    y, row = term.prompt(sid)
    check("Backspace leaves the mode", " › " in row and label.search(row) is None, term.text()[-900:])

# the web page: its own modeOf on the same states
CASES = [["", None], ["hello", None], ["/", ["/", "command", ""]], ["/cd", ["/", "command · local · 0 tok", "<folder>"]],
         ["/cd ~/x", ["/", "command · local · 0 tok", ""]], ["/compact", ["/", "tokens", ""]], ["/review", None], ["/home/x", None],
         ["!ls", ["$", "shell", ""]], [":w", [":", "command", ""]], ["::s1", None]]
HARNESS = r"""
let failed = false;
const commands = [{name: "cd", id: "c", cost: "local", hint: "<folder>"}, {name: "compact", id: "a", cost: "tokens", hint: ""}];
for (const [text, want] of CASES) {
    const mode = modeOf(text, commands, new Set(["cd", "compact", "review"]));
    const got = mode && [mode.sign, mode.label, mode.hint];
    const ok = JSON.stringify(got) === JSON.stringify(want);
    failed = failed || !ok;
    console.log((ok ? "ok   " : "FAIL ") + "web: " + JSON.stringify(text) + (ok ? "" : "  (" + JSON.stringify(got) + ")"));
}
process.exit(failed ? 1 : 0);
"""

def web() -> None:
    if shutil.which("node") is None:
        print("ok   no node here: the web page not run")
        return
    with open(os.path.join(HERE, "..", "..", "templates", "web.html"), encoding="utf-8") as f:
        page = f.read()
    at = page.index("var PROMPT_MODES")
    code = page[at:page.index("// its indicator: the badge", at)]
    done = subprocess.run(["node", "-e", code + f"const CASES = {json.dumps(CASES)};\n" + HARNESS], check=False, timeout=30)
    check("web: every state", done.returncode == 0)

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n'
                 f'[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n')
web()
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
term = None
try:
    for _ in range(600):
        if os.path.exists(f"{T}/sock"):
            break
        time.sleep(0.1)
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "w", "prompt": "hello"})["data"]["id"]
    time.sleep(3)  # its agent up: its skills and commands known
    term = Term()
    term.pump(3)
    if "asked again at the next start" in term.text():  # the map of this computer: not now
        term.send(b"n", 1)
    for _ in range(4):  # the session shown (Alt+N: the next one)
        if term.prompt(sid)[1]:
            break
        term.send(b"\x1bn", 1)
    terminal(term, sid)
finally:
    if term is not None:
        term.kill()
    core.terminate()
    try:
        core.wait(10)
    except subprocess.TimeoutExpired:
        core.kill()
    # what was started for this folder: each by its exact PID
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
