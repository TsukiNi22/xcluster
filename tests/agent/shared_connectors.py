#!/usr/bin/env python3
# The shared connectors ([mcp] shared): off by default (the custom MCP servers for the global session only); custom: the servers of
# [mcp] servers given to the sub-sessions of every agent - Claude Code (its MCP config), codex (-c mcp_servers.*, a local one through
# `xcluster mcp-run <name>`), opencode (OPENCODE_CONFIG_CONTENT), qwen (its system settings file); all: xcluster's own server too
# (XCLUSTER_SESSION of the session). The other agents are a fake program that writes down its arguments and its environment.
# Usage: tests/agent/shared_connectors.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The custom MCP servers shared with the sub-sessions of every agent."""
import json
import os
import stat
import subprocess
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("shared-connectors", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\ncodex = "{T}/dump.py"\nopencode = "{T}/dump.py"\n'
         'qwen = "{T}/dump.py"\n[mcp]\nservers = ["demo: /bin/echo hello world", "site: https://example.invalid/mcp"]\n', "fake_claude.py", enabled=True)
DUMP = '''#!/usr/bin/env python3
import json, os, sys
qwen = os.environ.get("QWEN_CODE_SYSTEM_SETTINGS_PATH", "")
settings = json.load(open(qwen, encoding="utf-8")) if qwen and os.path.exists(qwen) else None
with open(os.environ["FAKE_T"] + "/dump.log", "a", encoding="utf-8") as out:
    out.write(json.dumps({"argv": sys.argv[1:], "opencode": os.environ.get("OPENCODE_CONFIG_CONTENT", ""), "qwen": settings}) + "\\n")
'''

def runs() -> list:
    path = f"{c.T}/dump.log"
    if not os.path.exists(path):
        return []
    with open(path, encoding="utf-8") as text:
        return [json.loads(line) for line in text if line.strip()]

def run_of(word: str) -> dict:
    # the last run of the fake agent whose arguments carry this word (the prompt of its session)
    c.wait(lambda: any(word in r["argv"] for r in runs()), 15)
    return next((r for r in reversed(runs()) if word in r["argv"]), {})

def claude_servers(sid: str) -> dict:
    path = f"{c.T}/mcp-{sid}.json"
    c.wait(lambda: os.path.exists(path), 10)
    if not os.path.exists(path):
        return {}
    with open(path, encoding="utf-8") as text:
        return json.load(text).get("mcpServers", {})

def shared(value: str) -> None:
    c.ask({"cmd": "settings_set", "section": "mcp", "key": "shared", "value": value, "confirmed": True})  # a danger: confirmed

try:
    with open(f"{c.T}/dump.py", "w", encoding="utf-8") as out:
        out.write(DUMP)
    os.chmod(f"{c.T}/dump.py", os.stat(f"{c.T}/dump.py").st_mode | stat.S_IXUSR)
    c.start()
    c.spawn("codex-off", "prompt-off", backend="codex")
    argv = run_of("prompt-off").get("argv", [])
    check("off (default): no server for codex", bool(argv) and not any("mcp_servers." in a for a in argv), str(argv))
    plain = c.spawn("claude-off")
    check("      a Claude sub-session: xcluster's own server only", set(claude_servers(plain)) == {"xcluster"}, str(claude_servers(plain)))

    asked = c.ask({"cmd": "settings_set", "section": "mcp", "key": "shared", "value": "custom"})
    check("turned on: a danger confirmed first", "confirm:" in asked.get("error", ""), str(asked))
    shared("custom")
    c.spawn("codex-custom", "prompt-custom", backend="codex")
    argv = run_of("prompt-custom").get("argv", [])
    check("custom: codex gets them by -c, after exec", argv[:4] == ["exec", "--json", "--skip-git-repo-check", "-c"]
          and "mcp_servers.site.url=\"https://example.invalid/mcp\"" in argv and "mcp_servers.demo.args=[\"mcp-run\",\"demo\"]" in argv, str(argv))
    check("      a local one through xcluster mcp-run (its arguments not on its command line)", any(a.startswith("mcp_servers.demo.command=")
          and a.endswith(("xcluster-mcp\"", "xcluster\"")) for a in argv) and not any("hello" in a for a in argv), str(argv))
    check("      not xcluster's own server", not any("mcp_servers.xcluster" in a for a in argv))
    c.spawn("opencode-custom", "prompt-opencode", backend="opencode")
    inline = json.loads(run_of("prompt-opencode").get("opencode") or "{}").get("mcp", {})
    check("opencode: its inline config", inline.get("demo") == {"type": "local", "command": ["/bin/echo", "hello", "world"], "enabled": True}
          and inline.get("site", {}).get("type") == "remote", str(inline))
    c.spawn("qwen-custom", "prompt-qwen", backend="ollama-openai")
    servers = (run_of("prompt-qwen").get("qwen") or {}).get("mcpServers", {})
    check("qwen: its system settings", servers.get("demo") == {"command": "/bin/echo", "args": ["hello", "world"]}
          and servers.get("site") == {"httpUrl": "https://example.invalid/mcp"}, str(servers))
    claude = c.spawn("claude-custom")
    check("Claude Code: in its MCP config, beside xcluster's", {"demo", "site", "xcluster"} == set(claude_servers(claude)), str(claude_servers(claude)))

    shared("all")
    codex = c.spawn("codex-all", "prompt-all", backend="codex")
    argv = run_of("prompt-all").get("argv", [])
    check("all: xcluster's own server for codex, its session", "mcp_servers.xcluster.args=[\"mcp\"]" in argv
          and any(a.startswith("mcp_servers.xcluster.env=") and codex in a for a in argv), str(argv))

    ran = subprocess.run([fake_harness.BIN, "mcp-run", "demo"], env=c.env, capture_output=True, text=True, timeout=30, cwd=c.T)
    check("xcluster mcp-run: the server run in its place", ran.returncode == 0 and ran.stdout.strip() == "hello world", ran.stdout + ran.stderr)
    ran = subprocess.run([fake_harness.BIN, "mcp-run", "site"], env=c.env, capture_output=True, text=True, timeout=30, cwd=c.T)
    check("      not a local one: refused", ran.returncode == 1 and "no local server" in ran.stderr, ran.stderr)
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
