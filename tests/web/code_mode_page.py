#!/usr/bin/env python3
# The Code mode page of the settings: the stats of the code-mode skill for a period (codemode.py stats --format json), its settings
# (config.json of codemode), the route of each custom server (profile mode: > [mcp_sources] > [mcp] code_default > auto) written in the
# MCP config of the global session and in servers.json of codemode, the profiles and their MCP tools. A fake skill in the HOME of the test.
# Usage: tests/web/code_mode_page.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The Code mode page, the routes of the custom servers and the profiles."""
import json
import os
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

STATS = """#!/usr/bin/env python3
import json, sys
args = sys.argv[1:]
with open(__file__ + ".log", "a") as log:
    log.write(" ".join(args) + "\\n")
period = args[args.index("--period") + 1]
row = {"runs": 4, "calls": 30, "single": 2, "direct": 5, "all_calls": 37, "saved": 12000, "context": 8000, "share": 1087.2, "usd": 0.0}
print(json.dumps({"period": period, "scope": "the last " + period, "total": row,
                  "by": {"server": [dict(row, name="files")], "profile": [dict(row, name="blender")]}}))
"""
BLENDER = "tools: execute_blender_code\nserver: *blender*\nmode: direct\n---\nBlender: the whole task in one script.\n"

c = Core("code-page", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n[agent]\nallow_bypass = true\n'
         '[mcp]\ncode_mode = "on"\ncode_default = "external"\n'
         'servers = ["files: python3 /nowhere/files.py", "blenderx: python3 /nowhere/b.py", "other: python3 /nowhere/o.py"]\n'
         '[mcp_sources]\nother = "internal"\n', "fake_claude.py", enabled=True)
HOME = c.env["HOME"]
with open(f"{c.T}/cfg/config.toml", encoding="utf-8") as f:
    toml = f.read()
with open(f"{c.T}/cfg/config.toml", "w", encoding="utf-8") as f:  # one [global] table: the harness writes it
    f.write(toml.replace("[global]\nenabled = true\n", '[global]\nenabled = true\npermission_mode = "bypassPermissions"\n', 1))
SKILL = f"{HOME}/.claude/skills/code-mode"
CODEMODE = f"{HOME}/.local/share/codemode"
os.makedirs(f"{SKILL}/scripts")
os.makedirs(f"{SKILL}/profiles")
with open(f"{SKILL}/scripts/codemode.py", "w", encoding="utf-8") as out:
    out.write(STATS)
with open(f"{SKILL}/profiles/blender.md", "w", encoding="utf-8") as out:
    out.write(BLENDER)

def rows(section: str = "") -> list:
    return c.ask({"cmd": "settings_get", **({"section": section} if section else {})}).get("data") or []

def row(section: str, key: str) -> dict:
    return next((r for r in rows(section) if r.get("key") == key), {})

def mcp() -> dict:
    try:
        with open(f"{c.T}/mcp.json", encoding="utf-8") as f:
            return json.load(f).get("mcpServers", {})
    except (OSError, ValueError):
        return {}

def read(path: str) -> dict:
    try:
        with open(path, encoding="utf-8") as f:
            return json.load(f)
    except (OSError, ValueError):
        return {}

try:
    c.start()
    check("the global session started: its MCP config written", c.wait(lambda: "xcluster" in mcp(), 20), json.dumps(mcp())[:400])
    c.wait(lambda: any(r.get("key") == "ovs:g" for r in rows("overview")), 20)  # the settings as they are taken by the notes (a change seen from then)
    servers = mcp()
    check("route by a profile (mode: direct): blenderx direct", "blenderx" in servers, json.dumps(servers)[:400])
    check("route by the global default (external): files out of the list", "files" not in servers, json.dumps(servers)[:400])
    check("      the codemode server given (not in Claude Code)", servers.get("codemode", {}).get("args", [""])[-1] == "serve", json.dumps(servers)[:400])
    moved = read(f"{CODEMODE}/servers.json")
    check("      files in servers.json of codemode, origin xcluster", moved.get("files", {}).get("origin") == "xcluster", json.dumps(moved)[:300])
    code = json.loads(servers.get("xcluster", {}).get("env", {}).get("XCLUSTER_CODE_SERVERS", "{}"))
    check("route by the source (internal): other through execute", "other" in code and "other" not in servers, json.dumps(servers)[:400])

    pages = [r.get("page") for r in rows()]
    check("the page Code mode between Overview and Debug", "Code mode" in pages and pages.index("Code mode") > len(pages) - 1 - pages[::-1].index("Overview")
          and pages.index("Code mode") < pages.index("Debug"), str(sorted(set(pages)))[:300])
    keys = [r.get("key") for r in rows("code_mode")]
    check("      xcluster's stats, the skill's, a server, a profile", {"cm_internal", "cm_external", "cm_prof:blender"} <= set(keys), str(keys))
    check("      the stats of the skill read (7d)", c.wait(lambda: "37 calls" in row("code_mode", "cm_external").get("value", ""), 10), json.dumps(row("code_mode", "cm_external")))
    check("      at a glance first: the key numbers as tiles", keys[0] == "cm_summary"
          and c.wait(lambda: "37 calls · " in row("code_mode", "cm_summary").get("value", "") and " failed" in row("code_mode", "cm_summary").get("value", ""), 5),
          json.dumps(row("code_mode", "cm_summary")))
    check("      the share saved: saved of saved + kept in context, 0..100 (never the skill's own %)", "60% saved" in row("code_mode", "cm_summary").get("value", ""),
          json.dumps(row("code_mode", "cm_summary")))
    check("      by server", c.wait(lambda: "37 calls" in row("code_mode", "cm_srv:files").get("value", ""), 5), str(keys))
    check("      a profile: its header and its stats", "mode direct" in row("code_mode", "cm_prof:blender").get("value", "")
          and "37 calls" in row("code_mode", "cm_prof:blender").get("value", ""), json.dumps(row("code_mode", "cm_prof:blender")))
    c.ask({"cmd": "settings_set", "section": "mcp", "key": "code_stats_period", "value": "30d"})
    check("the period changed: read for 30d", c.wait(lambda: "the last 30d" in row("code_mode", "cm_external").get("value", ""), 10),
          json.dumps(row("code_mode", "cm_external")))
    sources = {r.get("key"): r for r in rows("mcp_sources")}
    check("a route per server", {"files", "blenderx", "other"} <= set(sources) and sources["other"].get("value") == "internal", json.dumps(sources)[:400])
    check("      the profile's mode told over it", "profile blender" in sources.get("blenderx", {}).get("help", ""), sources.get("blenderx", {}).get("help", ""))

    c.ask({"cmd": "settings_set", "section": "codemode", "key": "priority", "value": "cost"})
    c.ask({"cmd": "settings_set", "section": "codemode", "key": "remind_after", "value": "5"})
    conf = read(f"{CODEMODE}/config.json")
    check("the skill's settings in its config.json", conf.get("priority") == "cost" and conf.get("remind_after") == 5, json.dumps(conf))
    c.ask({"cmd": "settings_set", "section": "codemode", "key": "remind_after", "value": "0"})
    conf = read(f"{CODEMODE}/config.json")
    check("      0: back to the preset", "remind_after" not in conf and conf.get("priority") == "cost", json.dumps(conf))
    with open(f"{c.T}/cfg/config.toml", encoding="utf-8") as f:
        check("      never in config.toml", "[codemode]" not in f.read())

    bad = c.ask({"cmd": "code_profile_write", "name": "files", "text": "server: files\nmode: sideways\n---\nnotes\n"})
    check("a profile with an unknown mode: refused", not bad.get("ok", True) or "error" in bad, json.dumps(bad)[:300])
    wrote = c.ask({"cmd": "code_profile_write", "name": "files", "text": "server: files\nmode: direct\n---\nFiles: list then read in one script.\n"})
    check("a profile written by a session", os.path.isfile(f"{CODEMODE}/profiles/files.md") and "files=direct (profile files)" in json.dumps(wrote), json.dumps(wrote)[:400])
    listed = c.ask({"cmd": "code_profile_list"}).get("data") or []
    mine = next((p for p in listed if p.get("name") == "files"), {})
    check("      listed: it applies to files, yours", mine.get("applies_to") == ["files"] and mine.get("shipped") is False, json.dumps(listed)[:400])
    text = (c.ask({"cmd": "code_profile_read", "name": "files"}).get("data") or {}).get("text", "")
    check("      read back", "list then read in one script" in text, text)
    sub = c.ask({"cmd": "sub_tools"}).get("data") or {}
    check("the sub-sessions have the profile tools", "code_profile_write" in sub.get("tools", []), json.dumps(sub)[:300])

    c.ask({"cmd": "settings_set", "section": "mcp", "key": "code_default", "value": "direct"})
    # the routes changed (a profile's mode:, the global route): the global session, idle and cold, started again by itself, its config written again
    restarted = lambda: "files" in mcp() and "files" not in read(f"{CODEMODE}/servers.json")
    check("the routes changed: the global session started again with them", c.wait(restarted, 25),
          json.dumps(read(f"{CODEMODE}/servers.json")) + json.dumps(mcp())[:300])
    check("      the codemode server no more given (no external one)", "codemode" not in mcp(), json.dumps(mcp())[:300])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
