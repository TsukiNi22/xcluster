#!/usr/bin/env python3
# The pictures of a prompt for codex and opencode: files of their command line, "[Image #N]" kept in the text, the line of xcluster after it; none without a picture.
# Usage: tests/session/pictures_drivers.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Pictures given to the per-turn agents."""
import json
import os

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[sessions]\ndescribe = "off"\n[commands]\ncodex = "{AGENT}"\nopencode = "{AGENT}"\nclaude = "{AGENT}"\n'

def calls(c: Core) -> list:  # (describe = "off": no one-shot of a small model between the turns looked at)
    return [json.loads(line[5:]) for line in c.log().splitlines() if line.startswith("ARGS ")]

def picture(c: Core, sid: str, ident: str) -> str:
    folder = f"{c.T}/data/attachments/{sid}"
    os.makedirs(folder, exist_ok=True)
    path = f"{folder}/{ident}-shot.png"
    with open(path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n" + bytes(32))
    with open(f"{folder}/.{ident}.info", "w", encoding="utf-8") as out:
        json.dump({"from": "phone app", "name": "shot.png", "width": 4, "height": 2, "full": ""}, out)
    return path

c = Core("pictures", CONFIG, "fake_codex.py", {"FAKE_ARGS": "1"})
try:
    c.start("--no-global")
    for backend, option in (("codex", "--image="), ("opencode", "--file=")):
        seen = len(calls(c))
        sid = c.spawn(backend, "hello", backend=backend)
        check(f"{backend}: a session", bool(sid) and c.wait(lambda: len(calls(c)) > seen, 15), str(calls(c)))
        args = calls(c)[-1]
        check(f"{backend}: no picture, no option, no line", not any(a.startswith(option) for a in args) and "xcluster-attachments" not in args[-1], str(args))
        for paths, text in (([picture(c, sid, "aaaaaaaa")], "[Image #1]"), ([picture(c, sid, "bbbbbbbb"), picture(c, sid, "cccccccc")], "two [Image #1] [Image #2]")):
            seen = len(calls(c))
            c.ask({"cmd": "send", "session": sid, "text": text, "images": paths})
            check(f"{backend}: {len(paths)} picture(s) sent", c.wait(lambda: len(calls(c)) > seen, 15), str(calls(c)))
            args = calls(c)[-1]
            check(f"{backend}: each a file of the command", [a[len(option):] for a in args if a.startswith(option)] == paths, str(args))
            check(f"{backend}: the text, then the line", args[-1].startswith(text) and '<xcluster-attachments from="phone app">#1 shot.png 4x2 ' + paths[0] in args[-1], args[-1])
    check("the core alive", c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
