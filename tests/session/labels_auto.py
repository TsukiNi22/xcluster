#!/usr/bin/env python3
# The labels guessed at the start of a session ([sessions] auto_label): a category from the words of its prompt and its folder as tag,
# marked as guessed until someone sets them; the lists / spawns of the global session point out the sessions without a label or with
# guessed ones ([sessions] label_hints); both off: nothing guessed, nothing said.
# Usage: tests/session/labels_auto.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The labels guessed at the start of a session."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[commands]\nclaude = "{AGENT}"\n'

c = Core("labels-auto", CONFIG, "fake_claude.py")
c.start("--no-global")
made = c.ask({"cmd": "spawn", "origin": "mcp", "cwd": f"{c.T}/work", "name": "bug", "prompt": "fix the crash of the parser"})
sid = (made.get("data") or {}).get("id", "")
check(f"spawned: {made}", bool(sid))
check(f"the spawn tells the guess: {made}", "guessed: category bugfix, tags work" in str((made.get("data") or {}).get("labels", "")))
item = c.listed(sid)
check(f"labelled at the start: {item}", item.get("category") == "bugfix" and item.get("tags") == ["work"])
check(f"marked as guessed: {item}", item.get("labels_auto") is True)
listed = c.ask({"cmd": "list", "origin": "mcp"}).get("data") or []
mine = next((s for s in listed if s.get("id") == sid), {})
check(f"the list of the global session points it out: {mine}", "guessed from its prompt" in str(mine.get("labels", "")))
c.ask({"cmd": "describe", "origin": "mcp", "session": sid, "category": "refactor", "tags": ["parser"]})
item = c.listed(sid)
check(f"set by the global session: no longer a guess: {item}", item.get("category") == "refactor" and item.get("labels_auto") is False)
listed = c.ask({"cmd": "list", "origin": "mcp"}).get("data") or []
mine = next((s for s in listed if s.get("id") == sid), {})
check(f"nothing said once set: {mine}", "labels" not in mine)
c.stop()
c.clean()

# both off: nothing guessed, nothing said
c = Core("labels-off", CONFIG.replace("[autonome]", "[sessions]\nauto_label = false\nlabel_hints = false\n[autonome]"), "fake_claude.py")
c.start("--no-global")
made = c.ask({"cmd": "spawn", "origin": "mcp", "cwd": f"{c.T}/work", "name": "bug", "prompt": "fix the crash of the parser"})
sid = (made.get("data") or {}).get("id", "")
item = c.listed(sid)
check(f"auto_label off: no labels: {item}", item.get("category", "") == "" and not item.get("tags"))
check(f"label_hints off: nothing said: {made}", "labels" not in (made.get("data") or {}))
c.stop()
c.clean()
fake_harness.finish()
