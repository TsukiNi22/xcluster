#!/usr/bin/env python3
# Providers: the models Claude Code tells are offered (a new one without a release) with their thinking levels; a Codex session
# counts its cached tokens once, shows no cost rather than $0, and takes its context window and plan limits from its rollout.
# Usage: tests/agent/providers.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Providers: models, thinking levels, usage and limits."""
import json

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

MODELS = [{"value": "default", "resolvedModel": "claude-opus-9-9", "displayName": "Default", "description": "Opus 9.9 · x", "supportsEffort": True,
           "supportedEffortLevels": ["low", "high"]},
          {"value": "opus", "resolvedModel": "claude-opus-9-9", "displayName": "Opus", "description": "Opus 9.9 · x", "supportsEffort": True,
           "supportedEffortLevels": ["low", "high"]},
          {"value": "haiku", "resolvedModel": "claude-haiku-9-9", "displayName": "Haiku", "description": "Haiku 9.9 · y"}]
CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[agent]\nrtk_hook = false\n[commands]\nclaude = "{T}/claude"\ncodex = "{AGENT}"\n'

c = Core("providers", CONFIG, "fake_codex.py", {"FAKE_CLAUDE_MODELS": json.dumps(MODELS), "FAKE_CODEX_USAGE": "1"}, enabled=True)
c.env["CODEX_HOME"] = f"{c.T}/codex"
with open(f"{c.T}/claude", "w", encoding="utf-8") as link:
    link.write(f'#!/bin/sh\nexec python3 "{fake_harness.HERE}/fake_claude.py" "$@"\n')
import os
os.chmod(f"{c.T}/claude", 0o700)

def status(sid: str) -> dict:
    return c.ask({"cmd": "status", "session": sid}).get("data") or {}

def models() -> list:
    return [m.get("model") for m in (c.ask({"cmd": "models_policy"}).get("data") or {}).get("models", [])]

try:
    c.start()
    claude = c.spawn("cl", "hello")
    check("a session of Claude Code", c.wait(lambda: c.listed(claude).get("state") == "idle", 20), str(c.listed(claude)))
    check("the models it tells are offered", c.wait(lambda: os.path.exists(f"{c.T}/data/models-claude.json"), 15)
          and c.wait(lambda: "claude-opus-9-9" in models() and "claude-haiku-9-9" in models(), 70, 2), str(models()))
    refused = json.dumps(c.ask({"cmd": "apply", "kind": "effort", "value": "max", "scope": "here", "session": claude}))
    check("a level its model has not: refused", "not for" in refused and "low" in refused, refused[:300])

    codex = c.spawn("cx", "hi", backend="codex")
    check("a session of Codex", c.wait(lambda: status(codex).get("tokens", {}).get("total"), 20), json.dumps(status(codex))[:400])
    told = status(codex)
    check("     cached tokens counted once", told.get("tokens", {}).get("total") == 1050, json.dumps(told.get("tokens")))
    check("     no cost told: not $0", told.get("cost_usd") == "local / unknown", str(told.get("cost_usd")))
    check("     its window and context from its rollout", told.get("context", {}).get("window") == 475000 and told.get("context", {}).get("used") == 25080,
          json.dumps(told.get("context")))
    def again(text: str, total: int) -> None:
        c.ask({"cmd": "send", "session": codex, "text": text})
        c.wait(lambda: status(codex).get("tokens", {}).get("total", 0) >= total and c.listed(codex).get("state") == "idle", 20)
        told = status(codex).get("tokens", {})
        check(f"     {text}: the turn counted, not the total of the thread", told.get("total") == total, json.dumps(told))

    again("a second turn", 2100)
    c.stop()
    c.start()
    again("a turn after a restart", 3150)
    usage = c.ask({"cmd": "usage", "vendor": "codex"}).get("data") or {}
    check("     the limits of its plan", '"used_percent": 19' in json.dumps(usage) and '"used_percent": 17' in json.dumps(usage), json.dumps(usage)[:600])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
