#!/usr/bin/env python3
# The voice closed takes nothing back on screen: its live line gone at once (close, cancel), a chunk heard after the close ignored, one listener however often the key is pressed, the microphone released
# (voice-listen stopped) after a while in push mode, and an interface of the core never starting a listener of its own. voice-listen: a fake one.
# Usage: tests/voice/voice_release.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The voice closes, and its microphone with it."""
import os
import pty
import signal
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_harness import BIN, Core, check, finish  # noqa: E402

# the fake voice-listen: its pid noted, "ready", then what T/say holds written once as the live hypothesis (stderr)
LISTEN = """#!/usr/bin/env python3
import os, sys, time
T = os.environ["FAKE_T"]
with open(f"{T}/listen.pids", "a", encoding="utf-8") as out:
    out.write(f"{os.getpid()}\\n")
sys.stderr.write("voice-listen: ready\\n")
sys.stderr.flush()
while True:
    try:
        with open(f"{T}/say", encoding="utf-8") as heard:
            text = heard.read()
        os.unlink(f"{T}/say")
        sys.stderr.write("\\r\\033[K" + text)
        sys.stderr.flush()
    except OSError:
        pass
    time.sleep(0.05)
"""
CONFIG = """[voice]
enabled = true
mode = "%s"
listen_command = "{T}/listen.py"
say_command = "true"
speak = false
[global]
[sessions]
"""

def started(core: Core) -> list:
    try:
        with open(f"{core.T}/listen.pids", encoding="utf-8") as pids:
            return [int(line) for line in pids.read().split()]
    except OSError:
        return []

def alive(pid: int) -> bool:
    try:
        os.kill(pid, 0)
        return True
    except OSError:
        return False

def voice(core: Core) -> dict:
    return core.sync().get("voice") or {}

def lines(core: Core) -> list:
    return [p.get("text", "") for p in voice(core).get("pending", [])]

def say(core: Core, text: str) -> None:
    with open(f"{core.T}/say.new", "w", encoding="utf-8") as out:
        out.write(text)
    os.replace(f"{core.T}/say.new", f"{core.T}/say")

def press(core: Core, action: str = "toggle") -> None:
    core.ask({"cmd": "voice", "action": action})

def new_core(name: str, mode: str) -> Core:
    core = Core(name, CONFIG % mode, "fake_claude.py")
    with open(f"{core.T}/listen.py", "w", encoding="utf-8") as out:
        out.write(LISTEN)
    os.chmod(f"{core.T}/listen.py", 0o755)
    core.start()
    core.interface()
    return core

def end(core: Core) -> None:
    # exact PIDs only: the core and the listeners it started
    core.synced = False
    core.stop()
    for pid in started(core):
        if alive(pid):
            os.kill(pid, signal.SIGKILL)

# ---- push-to-talk ---- #
core = new_core("voicepush", "push")
try:
    time.sleep(1)
    check("push mode: nothing records before the first press", started(core) == [], str(started(core)))

    press(core)
    check("the key: one listener", core.wait(lambda: len(started(core)) == 1, 10), str(started(core)))
    check("the key: ready", core.wait(lambda: voice(core).get("ready", False), 10))
    say(core, "hello there")
    check("the live line shown", core.wait(lambda: lines(core) == ["hello there ..."], 10), str(lines(core)))

    press(core)
    check("closed: the live line gone at once", lines(core) == [] and not voice(core).get("listening", True), str(voice(core)))
    say(core, "heard too late")
    time.sleep(1)
    check("a chunk after the close: ignored", lines(core) == [], str(lines(core)))

    press(core)
    press(core)
    press(core)
    check("pressed again and again: the same listener", len(started(core)) == 1 and voice(core).get("listening", False), str(started(core)))
    say(core, "drop me")
    check("open again: the live line back", core.wait(lambda: lines(core) == ["drop me ..."], 10), str(lines(core)))
    press(core, "cancel")
    check("cancel: the live line gone", lines(core) == [], str(lines(core)))

    press(core)  # closed
    first = started(core)[0]
    check("closed a while: the listener stopped, the microphone released", core.wait(lambda: not alive(first), 40), str(first))
    time.sleep(12)  # past the restart after a crash: still none
    check("released: none started again", len(started(core)) == 1, str(started(core)))
    press(core)
    check("the next press: a listener again", core.wait(lambda: len(started(core)) == 2, 10), str(started(core)))
finally:
    end(core)

# ---- always listening, with an interface of the core ---- #
core = new_core("voiceauto", "auto")
front = None
try:
    check("auto mode: one listener at the start", core.wait(lambda: len(started(core)) == 1, 15), str(started(core)))
    master, slave = pty.openpty()
    front = subprocess.Popen([BIN], env=dict(core.env, TERM="xterm-256color"), stdin=slave, stdout=slave, stderr=slave, cwd=core.T, start_new_session=True)
    os.close(slave)

    def drain() -> None:
        try:
            while os.read(master, 65536):
                pass
        except OSError:
            pass

    threading.Thread(target=drain, daemon=True).start()
    time.sleep(5)
    check("an interface of the core: no listener of its own", front.poll() is None and len(started(core)) == 1, str(started(core)))
finally:
    if front is not None:
        front.kill()  # this process only
        front.wait()
    end(core)

finish()
