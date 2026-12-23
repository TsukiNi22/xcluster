#!/usr/bin/env python3
# The MCP server of the global session lost (3.5.0): xcluster mcp polls the core every 3 s once started; seen, then silent while the global
# session's agent runs (it crashed, was killed: Claude Code never starts it again, its tools gone), the global session is started again on the
# same conversation, told to the user; never again before a new server polled (no loop), never for a session whose server was never seen.
# Usage: tests/agent/mcp_reconnect.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The global session's MCP server lost: its tools brought back."""
import json
import subprocess
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("mcp-reconnect", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", {"XCLUSTER_MCP_LOST_SECONDS": "4"},
         enabled=True)

def told() -> str:
    # the notices of the core (its popups / status line)
    return "\n".join(n.get("text", "") for n in c.ask({"cmd": "notices"}).get("data") or [])

def starts() -> int:
    # the starts of the global session (the only session here): its streamed agent, not a helper run once (a title, a summary)
    return sum(1 for line in c.log().splitlines() if line.startswith("ARGV ") and "--input-format" in line)

try:
    c.start()
    c.wait(lambda: c.listed("g").get("state") == "idle" and starts() >= 1, 20)
    first = starts()
    time.sleep(8)
    check("no server ever seen: never started again", starts() == first, f"{first} -> {starts()}")
    env = {k: v for k, v in c.env.items() if k != "XCLUSTER_SESSION"}
    server = subprocess.Popen([fake_harness.BIN, "mcp"], env=env, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=c.T)
    assert server.stdin is not None
    server.stdin.write((json.dumps({"jsonrpc": "2.0", "id": 1, "method": "initialize", "params": {"protocolVersion": "2025-06-18", "capabilities": {},
                                    "clientInfo": {"name": "test", "version": "1"}}}) + "\n").encode())
    server.stdin.flush()
    time.sleep(8)
    check("its server polling: left alone", starts() == first, f"{first} -> {starts()}")
    server.kill()  # its own child, by its PID
    server.wait()
    check("its server killed: the global session started again", c.wait(lambda: starts() > first, 30), f"{first} -> {starts()}")
    check("     told to the user", c.wait(lambda: "xcluster tools of the global session were lost" in told(), 10), told()[-600:])
    again = starts()
    time.sleep(10)
    check("     once: no new server, no new restart (no loop)", starts() == again, f"{again} -> {starts()}")
finally:
    c.clean()
fake_harness.finish()
