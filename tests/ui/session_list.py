#!/usr/bin/env python3
# The session list of the terminal when it does not hold them all (18 sessions, a tree and the annexes, 10 to 30 rows): the shown one always
# whole in it, the hidden ones announced ("↑ N more" / "↓ N more") and reached by the wheel, none left out, kept in view on a resize.
# Usage: tests/ui/session_list.py [path/to/xcluster]   (default: <repository>/xcluster); needs python3-pyte
"""Every session of a list too long for its pane, reachable and the shown one in view."""
import fcntl
import os
import pty
import select
import shutil
import signal
import struct
import sys
import termios
import time

import pyte

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
import fake_harness as harness  # noqa: E402

COLUMNS = 160
LIST = 26  # the columns of the list read here: the start of its rows

class Term:
    """xcluster --tty in a pseudo terminal, its screen read by pyte."""

    def __init__(self, core: harness.Core, lines: int):
        env = {**core.env, "TERM": "xterm-256color", "XCLUSTER_TEST": "1"}
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execve(os.path.abspath(harness.BIN), [harness.BIN, "--tty"], env)
        self.screen = pyte.Screen(COLUMNS, lines)
        self.stream = pyte.ByteStream(self.screen)
        self.resize(lines)

    def resize(self, lines: int) -> None:
        self.screen.resize(lines=lines, columns=COLUMNS)
        fcntl.ioctl(self.fd, termios.TIOCSWINSZ, struct.pack("HHHH", lines, COLUMNS, 0, 0))
        self.pump(1)

    def pump(self, sec: float) -> None:
        end = time.time() + sec
        while time.time() < end:
            if select.select([self.fd], [], [], 0.05)[0]:
                try:
                    self.stream.feed(os.read(self.fd, 65536))
                except OSError:
                    return

    def rows(self) -> list:
        return [line[:LIST].rstrip() for line in self.screen.display]

    def text(self) -> str:
        return "\n".join(line.rstrip() for line in self.screen.display)

    def send(self, data: bytes, wait: float = 0.5) -> None:
        os.write(self.fd, data)
        self.pump(wait)

    def wheel(self, down: bool, row: int, times: int = 1) -> None:
        for _ in range(times):
            self.send(f"\x1b[<{65 if down else 64};5;{row}M".encode(), 0.25)

    def kill(self) -> None:
        try:
            os.kill(self.pid, signal.SIGKILL)
            os.waitpid(self.pid, 0)
        except OSError:
            pass

def drawn(term: Term, names: list) -> set:
    return {name for name in names if any(name in line for line in term.rows())}

def focus(core: harness.Core, term: Term, sid: str) -> None:
    core.ask({"cmd": "ui_focus", "session": sid})
    term.pump(1.2)

core = harness.Core("sessionlist", '[ui]\nnotify = false\nmachine_days = 0\nlayout = "list"\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py")
term = None
try:
    core.start("--no-global")
    core.interface()
    sids = {"boss": core.spawn("boss", kind="global")}
    for i in range(1, 5):
        sids[f"sub-{i}"] = core.spawn(f"sub-{i}", parent=sids["boss"], kind="sub-session")
    for i in range(1, 14):
        sids[f"ann-{i:02}"] = core.spawn(f"ann-{i:02}", kind="annex")
    for i, sid in enumerate(sids.values()):
        if i % 3 == 0:
            core.ask({"cmd": "describe", "session": sid, "text": f"about {i}"})
    core.ask({"cmd": "describe", "session": sids["ann-13"], "text": "the last words", "tags": ["tail"]})
    names = list(sids)
    harness.check("18 sessions started", all(sids.values()) and len(core.ask({"cmd": "list"}).get("data") or []) == len(names), str(sids))
    term = Term(core, 30)
    term.pump(2)
    if "asked again at the next start" in term.text():  # the map of this computer: not now
        term.send(b"n", 1)
    last = core.ask({"cmd": "list"}).get("data")[-1]["name"]
    for lines in (30, 20, 10):
        term.resize(lines)
        focus(core, term, sids[last])
        harness.check(f"{lines} rows: the last session shown is in the list", last in drawn(term, names), term.text())
        whole = drawn(term, names) == set(names)  # every session in the room: nothing to announce
        harness.check("     the ones over it announced", whole or any("↑ " in line and " more" in line for line in term.rows()), term.text())
        if lines > 10:
            harness.check("     its description under it", any("the last words" in line for line in term.rows()), term.text())
        focus(core, term, sids["boss"])
        harness.check("     the first one shown: in the list, the ones under it announced",
                      "boss" in drawn(term, names) and (whole or any("↓ " in line and " more" in line for line in term.rows())), term.text())
        seen = drawn(term, names)
        for _ in range(len(names) + 4):
            term.wheel(True, min(6, lines - 4))
            seen |= drawn(term, names)
        harness.check("     scrolled to the end: every session drawn, none left out", seen == set(names), f"missing {sorted(set(names) - seen)}\n{term.text()}")
        harness.check("     the end reached", last in drawn(term, names) and not any("↓ " in line and " more" in line for line in term.rows()), term.text())
        term.pump(2.5)
        harness.check("     the scroll kept over the refreshes", last in drawn(term, names), term.text())
    term.resize(30)
    focus(core, term, sids["ann-07"])
    term.resize(10)
    harness.check("the terminal made small: the shown one still in the list", "ann-07" in drawn(term, names), term.text())
finally:
    if term is not None:
        term.kill()
    core.synced = False
    core.stop()
    shutil.rmtree(core.T, ignore_errors=True)
harness.finish()
