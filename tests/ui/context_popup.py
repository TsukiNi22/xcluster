#!/usr/bin/env python3
# /context in a popup: the gauge of the session, what fills it (its parts as claude tells them, the room kept for the auto-compact, the
# deferred ones apart), its messages by kind, the tokens and cost of its turns; /context all: every session of this instance side by side,
# their sum; /context <id>: another one. The terminal colours the gauges and switches between the two with Tab.
# Usage: tests/ui/context_popup.py [path/to/xcluster]   (default: <repository>/xcluster)
"""/context in a popup, /context all."""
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

USAGE = {"categories": [{"id": "system_prompt", "name": "System prompt", "tokens": 2720, "kind": "used"},
                        {"id": "skills", "name": "Skills", "tokens": 9960, "kind": "used"},
                        {"id": "messages", "name": "Messages", "tokens": 1352, "kind": "used"},
                        {"id": "system_tools_deferred", "name": "System tools (deferred)", "tokens": 18566, "kind": "deferred"},
                        {"id": "autocompact_buffer", "name": "Autocompact buffer", "tokens": 33000, "kind": "buffer"},
                        {"id": "free_space", "name": "Free space", "tokens": 252000, "kind": "free"}],
         "totalTokens": 14032, "maxTokens": 300000, "rawMaxTokens": 300000, "autoCompactThreshold": 267000, "isAutoCompactEnabled": True,
         "messageBreakdown": {"toolCallTokens": 10, "toolResultTokens": 20, "attachmentTokens": 30, "assistantMessageTokens": 40, "userMessageTokens": 50}}

c = Core("context-popup", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py",
         {"FAKE_CONTEXT_USAGE": json.dumps(USAGE), "FAKE_CLAUDE_DELAY": "4", "XCLUSTER_CONTEXT_SECONDS": "1"})
try:
    c.start("--no-global")
    sid = c.spawn("first", "hello")
    two = c.spawn("second", "hello")
    for each in (sid, two):
        c.wait(lambda: c.listed(each).get("state") == "idle", 15)
        c.wait(lambda: "parts" in c.ask({"cmd": "status", "session": each}).get("data", {}).get("context", {}), 10)
    slash = lambda text, session=sid: c.ask({"cmd": "slash", "session": session, "text": text})
    data = slash("/context").get("data", {})
    text = data.get("message", "")
    check("/context: a popup", data.get("local") is True and data.get("ui") == "message" and text.startswith("# Context · " + sid + " · first"), json.dumps(data)[:300])
    check("     its gauge, the window of claude", "used: █" in text and "/ 300k" in text, text[:600])
    check("     the auto-compact", "auto-compact: at 267k (89%)" in text, text[:600])
    check("     what fills it, a share each", "## What fills it" in text and "| Skills |" in text and "■" in text and "| kept for the auto-compact | 33k" in text, text)
    check("     the deferred parts apart", "not in it (deferred, loaded when used): System tools (deferred) 19k" in text, text)
    check("     its messages by kind", "## Its messages by kind" in text and "| tool results | 20 |" in text, text)
    check("     its tokens and cost", "## Its tokens" in text and "| since its start |" in text and "turns: 1" in text, text[-900:])
    text = slash("/context all").get("data", {}).get("message", "")
    check("/context all: every session of this instance", text.startswith("# Context · every session of this instance (2)") and "● " + sid + " · first" in text
          and two + " · second" in text and "| all (2) |" in text and "in context: " in text and "the fullest: " in text, text)
    text = slash("/context " + two).get("data", {}).get("message", "")
    check("/context <id>: that one", text.startswith("# Context · " + two + " · second"), text[:200])
    # a long turn: its parts asked again while it runs (not only at its end), what came since counted in its messages
    asked = c.log().count("CONTEXT_ASKED")
    c.ask({"cmd": "send", "session": two, "text": "ticks"})
    check("a turn running: its parts asked again while it runs", c.wait(lambda: c.log().count("CONTEXT_ASKED_IN_TURN") >= 2, 10), str(c.log().count("CONTEXT_ASKED_IN_TURN")))
    text = slash("/context", two).get("data", {}).get("message", "")
    check("     what came since in its messages (~)", "| Messages | ~" in text and "| Skills | 10.0k |" in text, text[:900])
    c.wait(lambda: c.listed(two).get("state") == "idle", 10)
    check("     asked at its end too", c.log().count("CONTEXT_ASKED") > asked + 2, str(c.log().count("CONTEXT_ASKED") - asked))
    answer = slash("/context nobody")
    check("/context <unknown>: an error", answer.get("ok") is False or answer.get("data", {}).get("error") is True, json.dumps(answer)[:300])

    # the terminal: the popup, its gauge coloured, Tab: every session <-> this one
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
    try:
        text = pump(5)
        if "asked again at the next start" in text:
            os.write(fd, b"n")
        pump(1.5)
        os.write(fd, b"/context")
        pump(0.6)
        os.write(fd, b"\r")
        text = pump(2)
        check("the terminal: /context in a popup", "Context · s" in text and "What fills it" in text and "Tab: every session" in text, text[-3000:])
        y = next((y for y, line in enumerate(screen.display) if "used: █" in line), -1)
        x = screen.display[y].find("█") if y >= 0 else -1
        check("     its gauge coloured", y >= 0 and screen.buffer[y][x].fg not in ("default", screen.buffer[y][x - 3].fg), str(y))
        os.write(fd, b"\t")
        text = pump(2)
        check("     Tab: every session of this instance", "every session of this instance (2)" in text and "Tab: this session" in text, text[-3000:])
        os.write(fd, b"\t")
        text = pump(2)
        check("     Tab again: this session", "What fills it" in text and "Tab: every session" in text, text[-3000:])
        os.write(fd, b"\x1b")
        text = pump(1)
        check("     Esc: closed", "What fills it" not in text, text[-1500:])
    finally:
        try:
            os.kill(pid, signal.SIGKILL)
        except OSError:
            pass
    check("the core alive", c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
