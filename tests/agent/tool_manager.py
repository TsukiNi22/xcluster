#!/usr/bin/env python3
# The tool / skill manager (Settings > Tools): the catalog of what the agents were given (their init), a line per server, tool and skill on the
# settings page, a state set there applied live to the running claude agent (apply_flag_settings: permissions.deny, skillOverrides), a hidden
# tool named in a prompt given for that turn only (then hidden again), a whole server refused by one rule, the settings file of a new session,
# the uses of the interfaces counted (stats_note) and the Features / Bypasses blocks of the Stats session.
# Usage: tests/agent/tool_manager.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The tool / skill manager and the Features page."""
import json
import os
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

AGENT = {"FAKE_CLAUDE_TOOLS": "Bash,Read,mcp__xcluster__session_list,mcp__demo_srv__alpha_tool,mcp__demo_srv__beta_call",
         "FAKE_CLAUDE_SKILLS": "docs-update,report", "FAKE_CLAUDE_MCP": "xcluster,demo_srv"}

c = Core("toolmgr", '[ui]\nnotify = false\nmachine_days = 0\n[agent]\nrtk_hook = false\npoll_hint = false\n[commands]\nclaude = "{AGENT}"\n',
         "fake_claude.py", AGENT, enabled=True)

def flags() -> list:
    """Every overlay given the agents, oldest first."""
    return [json.loads(line[6:]) for line in c.log().splitlines() if line.startswith("FLAGS ")]

def last_flags() -> dict:
    found = flags()
    return found[-1] if found else {}

def denied() -> list:
    return last_flags().get("permissions", {}).get("deny", [])

def settings_of(sid: str) -> dict:
    """The settings file given at the latest start of a session, {} when none was given."""
    starts = [json.loads(line[5:]) for line in c.log().splitlines() if line.startswith("ARGV ")]
    mine = [argv for argv in starts if any(a.endswith(f"/settings/{sid}.json") for a in argv)]
    if not mine:
        return {}
    with open(mine[-1][mine[-1].index("--settings") + 1], encoding="utf-8") as out:
        return json.load(out)

def state(name: str, value: str) -> dict:
    return c.ask({"cmd": "settings_set", "section": "toolstate", "key": name, "value": value})

try:
    c.start()
    check("the global session idle", c.wait(lambda: c.listed("g").get("state") == "idle", 30))
    catalog_path = f"{c.T}/data/tools-catalog.json"
    check("its init kept in the catalog", c.wait(lambda: os.path.exists(catalog_path), 10))
    with open(catalog_path, encoding="utf-8") as out:
        catalog = json.load(out)
    check("the catalog: its MCP tools (not the built-in ones), its skills",
          sorted(catalog.get("mcp", {})) == ["mcp__demo_srv__alpha_tool", "mcp__demo_srv__beta_call", "mcp__xcluster__session_list"]
          and sorted(catalog.get("skill", {})) == ["docs-update", "report"], json.dumps(catalog)[:300])

    # ---- the page: a line per server, tool and skill
    found = c.ask({"cmd": "settings_search", "query": "alpha_tool"}).get("data") or []
    check("the Tools page lists a tool (section toolstate)", any(h.get("section") == "toolstate" and h.get("key") == "mcp__demo_srv__alpha_tool" for h in found), json.dumps(found)[:300])
    found = c.ask({"cmd": "settings_search", "query": "docs-update"}).get("data") or []
    check("... and a skill", any(h.get("section") == "toolstate" and h.get("key") == "docs-update" for h in found), json.dumps(found)[:300])
    check("the first overlay: nothing refused, every skill on", c.wait(lambda: last_flags().get("skillOverrides", {}).get("report") == "on", 15)
          and denied() == [], json.dumps(last_flags())[:300])

    # ---- a state set: applied live, written to <config>/tools.json (never config.toml)
    check("a tool set off: accepted", state("mcp__demo_srv__alpha_tool", "off").get("ok") is True)
    check("... refused to the running agent within the tick", c.wait(lambda: denied() == ["mcp__demo_srv__alpha_tool"], 15), json.dumps(last_flags())[:300])
    with open(f"{c.T}/cfg/tools.json", encoding="utf-8") as out:
        check("... kept in tools.json", json.load(out).get("states", {}).get("mcp__demo_srv__alpha_tool") == "off")
    with open(f"{c.T}/cfg/config.toml", encoding="utf-8") as out:
        check("... config.toml untouched", "alpha_tool" not in out.read())
    check("a bad state: refused", state("report", "maybe").get("ok") is not True)
    state("docs-update", "manual")
    check("a skill set manual: user-invocable-only", c.wait(lambda: last_flags().get("skillOverrides", {}).get("docs-update") == "user-invocable-only", 15),
          json.dumps(last_flags())[:300])

    # ---- manual: hidden, given for the turn of a prompt that names it
    state("mcp__demo_srv__beta_call", "manual")
    check("a tool set manual: refused", c.wait(lambda: sorted(denied()) == ["mcp__demo_srv__alpha_tool", "mcp__demo_srv__beta_call"], 15), json.dumps(last_flags())[:300])
    before = len(flags())
    c.ask({"cmd": "send", "session": "g", "text": "please use beta_call and /docs-update"})
    check("the prompt arrives", c.wait(lambda: "beta_call and /docs-update" in c.log(), 15))
    lines = c.log().splitlines()
    prompt_at = max(i for i, line in enumerate(lines) if "beta_call and /docs-update" in line)
    lifted = [json.loads(line[6:]) for line in lines[:prompt_at] if line.startswith("FLAGS ")][before:]
    check("named: given before the prompt reaches the agent (tool and skill)",
          bool(lifted) and lifted[-1]["permissions"]["deny"] == ["mcp__demo_srv__alpha_tool"] and lifted[-1]["skillOverrides"].get("docs-update") == "on",
          json.dumps(lifted)[:300])
    check("the turn over: hidden again", c.wait(lambda: sorted(denied()) == ["mcp__demo_srv__alpha_tool", "mcp__demo_srv__beta_call"]
          and last_flags().get("skillOverrides", {}).get("docs-update") == "user-invocable-only", 20), json.dumps(last_flags())[:300])
    with open(f"{c.T}/data/stats.jsonl", encoding="utf-8") as out:
        named = [json.loads(line).get("item") for line in out if '"kind":"named"' in line]
    check("the names counted (auto: shown back)", "mcp__demo_srv__beta_call" in named and "docs-update" in named, str(named))

    # ---- a whole server: one rule; a new session starts with it
    state("mcp__demo_srv", "off")
    check("a server off: one rule for all its tools", c.wait(lambda: denied() == ["mcp__demo_srv"], 15), json.dumps(last_flags())[:300])
    sid = (c.ask({"cmd": "spawn", "cwd": f"{c.T}/work", "name": "w1"}).get("data") or {}).get("id", "")
    check("a new session spawned", bool(sid) and c.wait(lambda: c.listed(sid).get("state") == "idle", 30))
    c.wait(lambda: bool(settings_of(sid)), 20)   # its agent starts after the session is listed idle
    given = settings_of(sid)
    check("its settings file: the refusals of the manager", given.get("permissions", {}).get("deny") == ["mcp__demo_srv"]
          and given.get("skillOverrides", {}).get("docs-update") == "user-invocable-only", json.dumps(given)[:300])
    for name in ("mcp__demo_srv", "mcp__demo_srv__alpha_tool", "mcp__demo_srv__beta_call", "docs-update"):
        state(name, "auto")
    check("back to auto (manual mode): nothing refused", c.wait(lambda: denied() == [] and last_flags().get("skillOverrides", {}).get("docs-update") == "on", 15),
          json.dumps(last_flags())[:300])

    # ---- the Features page
    check("a use of an interface counted", c.ask({"cmd": "stats_note", "kind": "palette", "name": "layout"}).get("ok") is True)
    check("an unknown kind refused", c.ask({"cmd": "stats_note", "kind": "secret", "name": "x"}).get("ok") is not True)
    c.ask({"cmd": "stats_note", "kind": "bypass", "name": "poll"})
    stats = c.ask({"cmd": "stats"})
    shown = json.dumps(c.ask({"cmd": "status", "session": (stats.get("data") or {}).get("id", "")}))
    check("the Stats session: Features, never used, Bypasses", all(k in shown for k in ("stats-features", "stats-features-never", "stats-bypasses")), shown[:300])
    check("... the palette use and the poll in it", r'[\"palette\",\"layout\",1,1]' in shown and "a wait by polling" in shown, shown[:300])
finally:
    c.clean()
fake_harness.finish()
