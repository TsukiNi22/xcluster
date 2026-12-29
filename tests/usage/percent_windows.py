#!/usr/bin/env python3
# The % beside the token counts follow a live window of the account: the one of [ui] tokens_window, else another one (named beside
# the %), never a window past its reset; 7d only, 5h only, both, none, expired; an API key session: no %.
# Usage: tests/usage/percent_windows.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The window the % of the token counts are of."""
import json
import os
import re
import tempfile
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
from fake_harness import Core, check, finish

AGENT_DIR = tempfile.mkdtemp(prefix="xc-percent-agent-")
AGENT = f"{AGENT_DIR}/agent"
# a claude telling the windows of the file FAKE_WINDOWS at each prompt: {"five_hour": [utilization, seconds before its reset], ...}
with open(AGENT, "w", encoding="utf-8") as out:
    out.write('''#!/usr/bin/env python3
import json, os, sys, time, uuid
session = str(uuid.uuid4())
print(json.dumps({"type": "system", "subtype": "init", "session_id": session, "model": "claude-sonnet-5-5", "tools": []}), flush=True)
for line in sys.stdin:
    if json.loads(line).get("type") != "user":
        continue
    with open(os.environ["FAKE_WINDOWS"], encoding="utf-8") as f:
        told = json.load(f)
    if told:
        windows = {name: {"utilization": used, "resets_at": int(time.time()) + left} for name, (used, left) in told.items()}
        print(json.dumps({"type": "rate_limit_event", "rate_limit_info": {"unifiedWindows": windows}}), flush=True)
    print(json.dumps({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": "ok"}]}}), flush=True)
    print(json.dumps({"type": "result", "subtype": "success", "result": "ok", "session_id": session, "usage": {"input_tokens": 1000, "output_tokens": 200}}), flush=True)
''')
os.chmod(AGENT, 0o755)
CONFIG = '[ui]\nnotify = false\nmachine_days = 0\ntokens_window = "5h"\n[commands]\nclaude = "{AGENT}"\n'
cores = []

def tell(c: Core, windows: dict) -> None:
    with open(f"{c.T}/windows.json", "w", encoding="utf-8") as f:
        json.dump(windows, f)

def started(name: str, windows: dict) -> tuple[Core, str]:
    c = Core(name, CONFIG, AGENT, {"ANTHROPIC_API_KEY": "test-key"})
    c.env["FAKE_WINDOWS"] = f"{c.T}/windows.json"
    cores.append(c)
    tell(c, windows)
    c.start("--no-global")
    return c, c.spawn(name, "go")

def label(c: Core, sid: str) -> str:
    return ((c.ask({"cmd": "status", "session": sid}).get("data") or {}).get("tokens") or {}).get("label", "")

def shows(c: Core, sid: str, pattern: str, name: str, wait: float = 20) -> None:
    c.wait(lambda: re.search(pattern, label(c, sid)) is not None, wait)
    check(name, re.search(pattern, label(c, sid)) is not None, label(c, sid))

try:
    c, sid = started("seven", {"seven_day": [0.06, 3 * 86400]})
    shows(c, sid, r"\(1\.0k / ~6\.0% 7d\)$", "7d only, 5h asked: the % of the week, named")  # weighted at the model's prices: 1.2k raw
    data = c.ask({"cmd": "usage", "vendor": "anthropic"}).get("data") or [{}]
    check("     one value for the week: seven_day and the windows agree", data[0].get("seven_day", {}).get("used_percent") == 6
          and [w.get("used_percent") for w in data[0].get("windows", []) if w.get("name") == "7d"] == [6], json.dumps(data[0]))
    tell(c, {"five_hour": [0.2, 3 * 3600], "seven_day": [0.09, 3 * 86400]})
    c.ask({"cmd": "send", "session": sid, "text": "again"})
    shows(c, sid, r"/ ~20%\)$", "both: the window asked for, not named")
    data = c.ask({"cmd": "usage", "vendor": "anthropic"}).get("data") or [{}]
    check("     the newest read of the week everywhere", data[0].get("seven_day", {}).get("used_percent") == 9
          and [w.get("used_percent") for w in data[0].get("windows", []) if w.get("name") == "7d"] == [9], json.dumps(data[0]))
    api = c.spawn("api", "go", backend="anthropic-api")
    c.wait(lambda: label(c, api).startswith("1.2k"), 20)
    time.sleep(3)
    check("an API key session: no %", label(c, api).startswith("1.2k") and "%" not in label(c, api), label(c, api))

    c, sid = started("five", {"five_hour": [0.3, 3 * 3600]})
    shows(c, sid, r"/ ~30%\)$", "5h only: its %")

    c, sid = started("none", {})
    c.wait(lambda: label(c, sid).startswith("1.2k"), 20)
    time.sleep(3)
    check("no window told: no %", label(c, sid) == "1.2k", label(c, sid))

    c, sid = started("expired", {"five_hour": [0.4, 25], "seven_day": [0.05, 3 * 86400]})
    shows(c, sid, r"/ ~40%\)$", "live 5h: its %", 15)
    shows(c, sid, r"/ ~5\.0% 7d\)$", "past its reset: the week, named (never the old 5h)", 40)
    data = c.ask({"cmd": "usage", "vendor": "anthropic"}).get("data") or [{}]
    check("     the window over: nothing used, no reset", data[0].get("five_hour", {}).get("used_percent", 0) == 0
          and data[0].get("five_hour", {}).get("resets_at", 0) == 0, json.dumps(data[0]))
finally:
    for core in cores:
        core.stop()
finish()
