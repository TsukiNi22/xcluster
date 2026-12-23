#!/usr/bin/env python3
# The duplicate skills of the tools page: the same name in a personal skill and a plugin, or in two plugins (identical or different), a skill
# alone left out, the copy to keep chosen, the grouped choice (a personal copy off at once, a plugin off at the next start when nothing of it is
# lost, else said why), a state set by hand winning, everything put back. Claude Code's directory is one of the test.
# Usage: tests/agent/duplicates.py [path/to/xcluster]   (default: <repository>/xcluster)
"""Duplicate skills: found, kept, turned off, put back."""
import json
import os
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

SKILLS = "cpp-style,notes,report,lonely,cpp-skills:cpp-style,mixed:notes,mixed:extra,diff:report,p1:shared,p2:shared"
AGENT = {"FAKE_CLAUDE_TOOLS": "Bash,Read", "FAKE_CLAUDE_SKILLS": SKILLS}

c = Core("duplicates", '[ui]\nnotify = false\nmachine_days = 0\n[agent]\nrtk_hook = false\npoll_hint = false\n[commands]\nclaude = "{AGENT}"\n',
         "fake_claude.py", AGENT, enabled=True)
HOME = f"{c.T}/claude"
c.env["CLAUDE_CONFIG_DIR"] = HOME

def skill(folder: str, name: str, text: str) -> None:
    os.makedirs(folder, exist_ok=True)
    with open(f"{folder}/SKILL.md", "w", encoding="utf-8") as out:
        out.write(f"---\nname: {name}\ndescription: >\n  {text}\n  on two lines\n---\n\n# {name}\n{text}\n")

def plugin(name: str, skills: dict) -> str:
    """A plugin installed: its skills (name -> text) in the default folder."""
    path = f"{HOME}/plugins/cache/m/{name}/1"
    for skill_name, text in skills.items():
        skill(f"{path}/skills/{skill_name}", skill_name, text)
    return path

def setup() -> None:
    skill(f"{c.T}/src/cpp-style", "cpp-style", "the style of C++")
    os.makedirs(f"{HOME}/skills")
    os.symlink(f"{c.T}/src/cpp-style", f"{HOME}/skills/cpp-style")   # a linked skill: resolved
    skill(f"{HOME}/skills/notes", "notes", "the notes")
    skill(f"{HOME}/skills/report", "report", "the report of today")
    skill(f"{HOME}/skills/lonely", "lonely", "alone")
    paths = {"cpp-skills@m": plugin("cpp-skills", {}), "mixed@m": plugin("mixed", {"notes": "the notes", "extra": "only there"}),
             "diff@m": plugin("diff", {"report": "the report of yesterday"}), "p1@m": plugin("p1", {"shared": "both plugins"}),
             "p2@m": plugin("p2", {"shared": "both plugins"})}
    # a plugin of a repository of several: its skills said by the entry of the marketplace
    skill(f"{paths['cpp-skills@m']}/skills/cpp/cpp-style", "cpp-style", "the style of C++")
    os.makedirs(f"{paths['cpp-skills@m']}/.claude-plugin")
    with open(f"{paths['cpp-skills@m']}/.claude-plugin/marketplace.json", "w", encoding="utf-8") as out:
        json.dump({"name": "m", "plugins": [{"name": "cpp-skills", "source": "./", "strict": False, "skills": ["./skills/cpp/"]}]}, out)
    with open(f"{HOME}/plugins/installed_plugins.json", "w", encoding="utf-8") as out:
        json.dump({"version": 2, "plugins": {key: [{"scope": "user", "installPath": path}] for key, path in paths.items()}}, out)
    with open(f"{HOME}/settings.json", "w", encoding="utf-8") as out:
        json.dump({"enabledPlugins": {key: True for key in paths}}, out)

def options(section: str) -> dict:
    return {o["key"]: o for o in (c.ask({"cmd": "settings_get", "section": section}).get("data") or [])}

def choose(key: str, value: str) -> dict:
    return c.ask({"cmd": "settings_set", "section": "tooldup", "key": key, "value": value, "confirmed": True})

def flags() -> list:
    return [json.loads(line[6:]) for line in c.log().splitlines() if line.startswith("FLAGS ")]

def override(name: str) -> str:
    found = flags()
    return found[-1].get("skillOverrides", {}).get(name, "") if found else ""

def started(name: str) -> dict:
    """A new session and the settings file its agent was given."""
    sid = (c.ask({"cmd": "spawn", "cwd": f"{c.T}/work", "name": name}).get("data") or {}).get("id", "")
    def settings() -> dict:
        for line in reversed(c.log().splitlines()):
            if not line.startswith("ARGV "):
                continue
            argv = json.loads(line[5:])
            if any(a.endswith(f"/settings/{sid}.json") for a in argv):
                with open(argv[argv.index("--settings") + 1], encoding="utf-8") as out:
                    return json.load(out)
        return {}
    c.wait(lambda: bool(settings()), 30)
    return settings()

try:
    setup()
    c.start()
    check("the global session idle", c.wait(lambda: c.listed("g").get("state") == "idle", 30))
    check("its skills in the catalog", c.wait(lambda: "p2:shared" in str(options("toolstate").keys()), 15))

    # ---- found: a personal skill and a plugin, two plugins; identical or different; a skill alone not
    pairs = options("tooldup")
    check("the pairs listed, not the skill alone", sorted(pairs) == ["duplicates", "keep:cpp-style", "keep:notes", "keep:report", "keep:shared"], str(sorted(pairs)))
    check("identical: the personal copy kept", pairs.get("keep:cpp-style", {}).get("value") == "cpp-style"
          and pairs["keep:cpp-style"]["help"].startswith("identical"), json.dumps(pairs.get("keep:cpp-style"))[:400])
    check("different: both kept", pairs.get("keep:report", {}).get("value") == "both" and pairs["keep:report"]["help"].startswith("different"),
          json.dumps(pairs.get("keep:report"))[:400])
    check("two plugins: the first by name kept", pairs.get("keep:shared", {}).get("value") == "p1:shared", json.dumps(pairs.get("keep:shared"))[:300])
    check("where each comes from, the recommended one", "plugin cpp-skills@m" in pairs["keep:cpp-style"]["help"]
          and "personal" in pairs["keep:cpp-style"]["help"] and "recommended: cpp-style" in pairs["keep:cpp-style"]["help"], pairs["keep:cpp-style"]["help"])
    tool = options("toolstate")
    check("the tag on the lines of the page", "duplicate (identical)" in tool.get("cpp-skills:cpp-style", {}).get("help", "")
          and "duplicate (different)" in tool.get("diff:report", {}).get("help", "")
          and "duplicate" not in tool.get("lonely", {}).get("help", "duplicate"), json.dumps(tool.get("cpp-skills:cpp-style"))[:300])
    hits = c.ask({"cmd": "settings_search", "query": "duplicate"}).get("data") or []
    check("the search finds them", any(h.get("key") == "keep:shared" for h in hits), json.dumps(hits)[:300])

    # ---- the preview before anything: what goes, what it saves, what stays and why
    preview = pairs["duplicates"]["help"]
    check("off by default: nothing changed", pairs["duplicates"]["value"] == "on" and "now off" not in tool["cpp-skills:cpp-style"]["help"], preview)
    check("the preview: the plugins that go, the tokens, the copy that stays", "the plugin cpp-skills@m" in preview and "the plugin p2@m" in preview
          and "diff@m" not in preview and "tokens saved in each session" in preview and "mixed:notes: Claude Code cannot hide one skill" in preview
          and "also has extra" in preview, preview)

    # ---- turned off: the plugins at a start, never a state written per skill
    check("the grouped choice accepted", choose("duplicates", "off").get("ok") is True)
    given = started("w1")
    check("a new agent: the redundant plugins switched off", given.get("enabledPlugins") == {"cpp-skills@m": False, "p2@m": False}, json.dumps(given)[:400])
    tool = options("toolstate")
    check("the page: off, why", "now off" in tool["cpp-skills:cpp-style"]["help"] and "now off" in tool["p2:shared"]["help"]
          and "now on" in tool["p1:shared"]["help"] and "copy still listed" in tool["mixed:notes"]["help"], tool["cpp-skills:cpp-style"]["help"])
    with open(f"{c.T}/cfg/tools.json", encoding="utf-8") as out:
        kept = json.load(out)
    check("one choice kept in tools.json, no state per skill", kept.get("duplicates") == "off" and not kept.get("states"), json.dumps(kept))

    # ---- the copy to keep: the plugin one -> the personal one off at once; a different pair once chosen
    check("keep the plugin copy", choose("keep:cpp-style", "cpp-skills:cpp-style").get("ok") is True)
    check("... the personal one off in the running agents", c.wait(lambda: override("cpp-style") == "off", 20), json.dumps(flags()[-1:])[:400])
    check("a copy that is none: refused", choose("keep:cpp-style", "nope").get("ok") is not True)
    choose("keep:report", "report")
    given = started("w2")
    check("a different pair chosen: its plugin goes, the one kept stays", given.get("enabledPlugins") == {"diff@m": False, "p2@m": False}
          and given.get("skillOverrides", {}).get("cpp-style") == "off", json.dumps(given)[:400])

    # ---- a state by hand wins
    c.ask({"cmd": "settings_set", "section": "toolstate", "key": "cpp-style", "value": "on", "confirmed": True})
    check("set on by hand: listed again", c.wait(lambda: override("cpp-style") == "on", 20), json.dumps(flags()[-1:])[:400])
    check("... said so", "set on by hand" in options("tooldup")["duplicates"]["help"], options("tooldup")["duplicates"]["help"])
    c.ask({"cmd": "settings_set", "section": "toolstate", "key": "cpp-style", "value": "auto", "confirmed": True})
    check("back to auto: off again", c.wait(lambda: override("cpp-style") == "off", 20), json.dumps(flags()[-1:])[:400])

    # ---- everything back
    check("duplicates on again", choose("duplicates", "on").get("ok") is True)
    check("... the personal copy back", c.wait(lambda: override("cpp-style") == "on", 20), json.dumps(flags()[-1:])[:400])
    given = started("w3")
    check("... no plugin switched off", "enabledPlugins" not in given and given != {}, json.dumps(given)[:300])
    check("nothing deleted", os.path.isfile(f"{HOME}/skills/cpp-style/SKILL.md") and os.path.isfile(f"{HOME}/plugins/cache/m/p2/1/skills/shared/SKILL.md"))
finally:
    c.clean()
fake_harness.finish()
