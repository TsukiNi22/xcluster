#!/usr/bin/env python3
# The usage by account: each turn tagged with the account Claude Code is logged in with then (~/.claude.json), a switch of login puts
# the next turns on the new one; the usage tells both (today, 7 days, lifetime, the active one first), how it is logged in (subscription,
# none), and the ledger keeps the accounts over a restart of the core.
# Usage: tests/usage/account_ledger.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The usage by account."""
import json
import os
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("account-ledger", '[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py",
         {"ANTHROPIC_API_KEY": ""})

def login(uuid: str, name: str) -> None:
    """The account Claude Code is logged in with (claude /login writes it)."""
    with open(f"{c.T}/home/.claude.json", "w", encoding="utf-8") as state:
        json.dump({"oauthAccount": {"accountUuid": uuid, "displayName": name, "planDisplayName": "Max"}}, state)

def anthropic() -> dict:
    """The usage of the anthropic vendor."""
    for item in c.ask({"cmd": "usage", "vendor": "anthropic"}).get("data") or []:
        return item
    return {}

def turns(item: dict) -> dict:
    return {a.get("name"): a.get("lifetime", {}).get("turns") for a in item.get("by_account", [])}

try:
    login("acc-1", "One")
    c.start("--no-global")
    sid = c.spawn("one", "hello")
    c.wait(lambda: c.listed(sid).get("state") == "idle" and turns(anthropic()).get("One · Max") == 1, 20)
    check("a turn tagged with the account logged in", turns(anthropic()) == {"One · Max": 1}, json.dumps(anthropic().get("by_account"))[:400])
    check("      logged in with a subscription", anthropic().get("login", {}).get("auth") == "subscription"
          and anthropic().get("login", {}).get("logged_in") is True, json.dumps(anthropic().get("login")))
    login("acc-2", "Two")
    c.ask({"cmd": "send", "session": sid, "text": "again"})
    c.wait(lambda: turns(anthropic()).get("Two · Max") == 1, 20)
    item = anthropic()
    check("a switch of login: the next turn on the new account", turns(item) == {"One · Max": 1, "Two · Max": 1}, json.dumps(item.get("by_account"))[:400])
    check("      the active one first", (item.get("by_account") or [{}])[0].get("active") is True
          and (item.get("by_account") or [{}])[0].get("id") == "acc-2", json.dumps(item.get("by_account"))[:400])
    os.remove(f"{c.T}/home/.claude.json")
    check("logged out: said", anthropic().get("login", {}).get("logged_in") is False and anthropic().get("login", {}).get("auth") == "none",
          json.dumps(anthropic().get("login")))
    c.stop()
    c.start("--no-global")
    check("the accounts kept over a restart (the ledger)", turns(anthropic()) == {"One · Max": 1, "Two · Max": 1}, json.dumps(anthropic().get("by_account"))[:400])
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
