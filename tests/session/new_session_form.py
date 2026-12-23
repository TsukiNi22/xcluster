#!/usr/bin/env python3
# The new session of an interface (Ctrl+T: the terminal and the window send its form to the action new_session, the web page and the app
# spawn): no folder, a neutral annex in a scratch folder of its own (<data dir>/scratch/<id>, a new one each time, kept when it closes); a
# global without a folder in the home; a sub-session / sub-global under the parent chosen, in its folder; a kind against the rules refused;
# "folder [backend]" typed still works; an attached terminal offers the four kinds, its parents and the counts of the "::" groups.
# Usage: tests/session/new_session_form.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Ctrl+T: kind, parent, scratch folder."""
import fcntl
import json
import os
import pty
import select
import signal
import struct
import termios
import time

import pyte

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import BIN, Core, check

CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n[sessions]\nsession_policy = "parent-child"\n'
c = Core("new-session-form", CONFIG, "fake_claude.py", enabled=True)
work = f"{c.T}/work"

def form(**values: str) -> dict:
    """The form of Ctrl+T sent like the terminal and the window send it."""
    return c.ask({"cmd": "action", "id": "new_session", "session": "g", "input": json.dumps(values)})

def made(answer: dict) -> dict:
    return c.listed((answer.get("data") or {}).get("focus", ""))

def attached() -> None:
    """A terminal attached to the core: it has no session of its own, everything it shows it is told."""
    pid, fd = pty.fork()
    if pid == 0:
        os.execve(BIN, [BIN, "--tty"], c.env)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", 50, 160, 0, 0))
    screen = pyte.Screen(160, 50)
    feed = pyte.ByteStream(screen)

    def pump(sec: float) -> str:
        end = time.time() + sec
        while time.time() < end:
            if select.select([fd], [], [], 0.05)[0]:
                try:
                    feed.feed(os.read(fd, 1 << 16))
                except OSError:
                    break
        return "\n".join(line.rstrip() for line in screen.display)

    def send(data: bytes, wait: float = 1.0) -> str:
        os.write(fd, data)
        return pump(wait)

    def struck(word: str) -> bool | None:
        for y, line in enumerate(screen.display):
            x = line.find(f" {word} ")
            if x >= 0 and "Kind" not in word:
                return screen.buffer[y][x + 1].strikethrough
        return None

    try:
        if "asked again at the next start" in pump(5):
            send(b"n")
        groups = send(b"::", 2)
        check("attached: the :: groups count their sessions", any("sub-session" in line and "1 session " in line for line in groups.split("\n")), groups[-2500:])
        send(b"\x7f\x7f")
        shown = send(b"\x14", 2)
        check("          the form: no kind struck out", "New session" in shown and struck("sub-session") is False and struck("sub-global") is False, shown[-2500:])
        send(b"\t")
        chosen = send(b"\x1b[C")
        check("          sub-session chosen, g its parent", "g · " in chosen and "(global)" in chosen, chosen[-2500:])
        before = {s.get("id") for s in c.ask({"cmd": "list"}).get("data", [])}
        send(b"\x13", 3)

        def new() -> list:
            return [s for s in c.ask({"cmd": "list"}).get("data", []) if s.get("id") not in before]

        c.wait(lambda: len(new()) == 1, 20)
        check("          created under g", [(s.get("kind"), s.get("parent")) for s in new()] == [("sub-session", "g")], str(new()))
        check("          the interface still running", os.waitpid(pid, os.WNOHANG) == (0, 0))
    finally:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass

try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle", 20)
    scratch = f"{c.T}/data/scratch"

    one = made(form(cwd="", kind="session (annex)"))
    two = made(form(cwd="", kind="session (annex)"))
    check("no folder: an annex in a scratch folder of its own", one.get("kind") == "annex" and one.get("cwd", "").startswith(scratch + "/") and os.path.isdir(one.get("cwd", "")), str(one))
    check("           a new one each time", two.get("cwd") not in ("", one.get("cwd")) and two.get("name", "").startswith("scratch"), str(two))
    lead = made(form(cwd=work, kind="sub-global", parent="g · global (global)", name="lead"))
    check("a sub-global under the parent chosen", (lead.get("kind"), lead.get("parent"), lead.get("cwd")) == ("sub-global", "g", work), str(lead))
    sub = made(form(cwd="", kind="sub-session", parent=f"{lead.get('id')} · lead (sub-global)"))
    check("a sub-session without a folder: under it, in its folder", (sub.get("kind"), sub.get("parent"), sub.get("cwd")) == ("sub-session", lead.get("id"), work), str(sub))
    top = made(form(cwd="", kind="global", name="other-root"))
    check("a global without a folder: the home, a root", top.get("kind") == "global" and top.get("parent", "") == "" and top.get("cwd") == c.env.get("HOME", os.path.expanduser("~")), str(top))
    bad = form(cwd=work, kind="sub-session", parent=f"{sub.get('id')} · x")
    check("under a sub-session: refused", not (bad.get("data") or {}).get("focus") and "children" in json.dumps(bad), str(bad))
    typed = made(c.ask({"cmd": "action", "id": "new_session", "session": "g", "input": work}))
    check("typed folder: an annex there", (typed.get("kind"), typed.get("cwd")) == ("annex", work), str(typed))
    web = c.ask({"cmd": "spawn", "cwd": "", "name": "", "kind": "annex", "origin": "web"})
    page = c.listed((web.get("data") or {}).get("id", ""))
    check("the web page: the same", page.get("kind") == "annex" and page.get("cwd", "").startswith(scratch + "/"), str(web) + str(page))
    c.ask({"cmd": "close", "session": one.get("id")})
    check("closed: its scratch folder kept", os.path.isdir(one.get("cwd", "")))
    c.ask({"cmd": "spawn", "cwd": work, "name": "under", "kind": "sub-session", "parent": "g"})
    attached()
finally:
    c.stop()
    c.clean()
fake_harness.finish()
