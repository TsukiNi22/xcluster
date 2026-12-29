#!/usr/bin/env python3
# Remote Control of Claude Code exists with its claude.ai login only: refused with a provider that uses an API key or another endpoint, offered
# with its own login.
# Usage: tests/session/remote_guard.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Remote Control offered only where Claude Code has it."""
import sys

sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

BASE = '[commands]\nclaude = "{AGENT}"\n[ui]\nnotify = false\nmachine_days = 0\n'

for provider in ("anthropic", "anthropic-api", "ollama", "openrouter"):
    c = Core("remote", BASE + f'[agent]\nprovider = "{provider}"\n', "fake_claude_ask.py", enabled=True)  # Remote Control is the global session's
    c.start()
    try:
        c.wait(lambda: c.listed("g") != {} or c.ask({"cmd": "status", "session": "g"}).get("ok"), 10)
        said = c.ask({"cmd": "remote", "on": True})
        if provider == "anthropic":
            check("own login: Remote Control offered", said.get("ok") is True, str(said)[:300])
        else:
            check(f"{provider}: Remote Control refused, told why", not said.get("ok") and "claude.ai login" in str(said), str(said)[:300])
            check(f"{provider}: turning it off still accepted", c.ask({"cmd": "remote", "on": False}).get("ok") is True)
    finally:
        c.stop()
# its own login, but claude inherits an environment that takes it elsewhere
for name in ("ANTHROPIC_API_KEY", "ANTHROPIC_AUTH_TOKEN", "ANTHROPIC_BASE_URL", "CLAUDE_CODE_USE_BEDROCK"):
    c = Core("remote", BASE + '[agent]\nprovider = "anthropic"\n', "fake_claude_ask.py", env={name: "1"}, enabled=True)
    c.start()
    try:
        c.wait(lambda: c.listed("g") != {} or c.ask({"cmd": "status", "session": "g"}).get("ok"), 10)
        said = c.ask({"cmd": "remote", "on": True})
        check(f"{name} set: Remote Control refused, the variable named", not said.get("ok") and name in str(said), str(said)[:300])
    finally:
        c.stop()
finish()
