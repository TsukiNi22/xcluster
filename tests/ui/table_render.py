#!/usr/bin/env python3
# A markdown table of an answer drawn in the terminal: an empty first header cell keeps the titles on their columns, the borders of every
# line at the same places (wide characters, emoji, <br>), in a narrow terminal cut or told, never a column lost in silence.
# Usage: tests/ui/table_render.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""The tables of an answer in the terminal."""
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

import pyte

LINES = 50
T = tempfile.mkdtemp(prefix="xc-tables-")
HERE = os.path.dirname(os.path.abspath(__file__))
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "xcluster")
FAKE = os.path.join(HERE, "..", "harness", "fake_claude.py")
REPLY = ("Sessions:\n\n| | Running now | Open | Used in last hour |\n|---|---|---|---|\n| Globals | 2 | 8 | 6 |\n| Total | 31 | 68 | 57 |\n\n"
         "| name | note | end |\n|:--|:-:|--:|\n| 中文 ✅ é | one<br>two | zz |\n\ndone-marker")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", FAKE_CLAUDE_REPLY=REPLY, XCLUSTER_TEST="1", TERM="xterm-256color")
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

def screen_of(columns: int, sid: str) -> list[list[str]]:
    """xcluster --tty of that width: its screen once the answer shows, cell by cell (a wide character: then an empty cell)."""
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(BIN, [BIN, "--tty"], ENV)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", LINES, columns, 0, 0))
    screen = pyte.Screen(columns, LINES)
    stream = pyte.ByteStream(screen)

    def pump(sec: float) -> None:
        end = time.time() + sec
        while time.time() < end:
            if select.select([fd], [], [], 0.05)[0]:
                try:
                    stream.feed(os.read(fd, 65536))
                except OSError:
                    return

    def text() -> str:
        return "\n".join(screen.display)

    try:
        pump(3)
        if "asked again at the next start" in text():
            os.write(fd, b"n")
            pump(1)
        for _ in range(4):  # the session shown (Alt+N: the next one)
            if "done-marker" in text():
                break
            os.write(fd, b"\x1bn")
            pump(1.5)
        return [[screen.buffer[y][x].data for x in range(columns)] for y in range(LINES)]
    finally:
        os.kill(pid, signal.SIGKILL)

def borders(row: list[str]) -> list[int]:
    return [x for x, ch in enumerate(row) if ch and ch in "│┬┼┴╭╮╰╯├┤"]  # the second cell of a wide character is empty

def tables(cells: list[list[str]]) -> list[list[list[str]]]:
    """Each framed table of the screen: its rows from ╭ to ╰."""
    out: list[list[list[str]]] = []
    open_at = None
    for row in cells:
        if "╭" in row and "┬" in row:  # its left and right edges, by cell: what is beside it on the screen (the side panels) is not of it
            left = row.index("╭")
            open_at = (left, row.index("╮", left) + 1 if "╮" in row[left:] else len(row), [])
        if open_at is not None:
            open_at[2].append(row[open_at[0]:open_at[1]])
            if "╰" in row:
                out.append(open_at[2])
                open_at = None
    return out

def columns_of(row: list[str]) -> list[str]:
    at = borders(row)
    return ["".join(row[a + 1:b]).strip() for a, b in zip(at, at[1:])]

for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\ntypewriter = false\n[user]\nname = "t"\nemail = "t@t.t"\n'
                 f'[usage]\naccount = false\n[commands]\nclaude = "{FAKE}"\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=T)
try:
    for _ in range(600):
        if os.path.exists(f"{T}/sock"):
            break
        time.sleep(0.1)
    sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "w", "prompt": "hello"})["data"]["id"]
    time.sleep(3)
    cells = screen_of(150, sid)
    shown = "\n".join("".join(row) for row in cells)
    found = tables(cells)
    check("both tables framed", len(found) == 2, shown)
    if len(found) == 2:
        first, second = found
        check("the empty first header cell kept: the titles on their columns", columns_of(first[1]) == ["", "Running now", "Open", "Used in last hour"], str(columns_of(first[1])))
        check("     the rows under them", columns_of(first[3]) == ["Globals", "2", "8", "6"], str(columns_of(first[3])))
        for name, one in (("first", first), ("second", second)):
            check(f"borders of the {name} table straight", len({tuple(borders(row)) for row in one}) == 1, "\n".join("".join(r) for r in one))
        two = [columns_of(row) for row in second]
        check("a <br> on two lines of its cell", any(r[1] == "one" for r in two if len(r) == 3) and any(r[1] == "two" for r in two if len(r) == 3), str(two))
    narrow = screen_of(56, sid)
    shown = "\n".join("".join(row) for row in narrow)
    found = tables(narrow)
    check("narrow: still framed, borders straight", len(found) >= 1 and all(len({tuple(borders(row)) for row in one}) == 1 for one in found), shown)
    check("narrow: the four columns there, cut, or the missing ones told", bool(found) and (len(columns_of(found[0][1])) == 4 or "more columns" in shown), shown)
finally:
    core.send_signal(signal.SIGTERM)
    try:
        core.wait(10)
    except subprocess.TimeoutExpired:
        core.kill()
sys.exit(1 if failed else 0)
