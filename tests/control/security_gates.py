#!/usr/bin/env python3
# Findings F1 and F4 of the security audit of 2026-10-21: the tools of the orchestrator that run a shell command are asked to a session other than
# the global one, and the runtime folder of xcluster is never a link.
# Usage: tests/control/security_gates.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The permission of heavy_run / jobs_add and the runtime folder of the socket."""

import json
import os

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

GATED = ["mcp__xcluster__heavy_run", "mcp__xcluster__jobs_add"]
CONFIG = '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n[orchestrator]\nenabled = true\nsub_add = true\n'

c = Core("security-gates", CONFIG, "fake_claude.py")
try:
    c.start("--no-global")
    sid = c.spawn("gated", "hello")
    settings = f"{c.T}/run/xcluster/settings/{sid}.json"
    check("its settings written", c.wait(lambda: os.path.exists(settings), 20), settings)
    with open(settings, encoding="utf-8") as file:
        permissions = json.load(file).get("permissions", {})
    check("the tools of xcluster still allowed", permissions.get("allow") == ["mcp__xcluster"], str(permissions))
    check("heavy_run and jobs_add asked", permissions.get("ask") == GATED, str(permissions))
finally:
    c.clean()

c = Core("security-folder", CONFIG, "fake_claude.py")
try:
    c.env["XCLUSTER_SOCKET"] = ""  # the runtime folder of xcluster: the one checked
    os.symlink(f"{c.T}/work", f"{c.T}/run/xcluster")
    c.start("--no-global", wait=False)
    check("a core never starts on a runtime folder that is a link", c.wait(lambda: c.core is not None and c.core.poll() is not None, 30))
    with open(f"{c.T}/core.err", encoding="utf-8", errors="replace") as file:
        said = file.read()
    check("why told", "is not yours" in said, said[-500:])
    check("no socket made through the link", not os.path.exists(f"{c.T}/work/control.sock"))
finally:
    c.clean()
fake_harness.finish()
