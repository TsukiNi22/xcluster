#!/usr/bin/env python3
# The numbers of /usage against known totals: a transcript message copied into a second file (a resumed conversation) counted once, the price of
# the model with its own cache read price, "answers" for the transcripts (not turns), tokens without what is read again from the cache, a ledger
# record that counted a whole conversation again (before 3.21.4) read at the price of its tokens, what no account holds shown as such.
# Usage: tests/usage/usage_numbers.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The numbers of the usage against known totals."""
import datetime
import json
import os
import time

import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("usage-numbers", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py")
try:
    project = f"{c.T}/home/.claude/projects/outside"
    os.makedirs(project)
    stamp = datetime.datetime.now(datetime.timezone.utc).isoformat().replace("+00:00", "Z")
    message = json.dumps({"type": "assistant", "timestamp": stamp, "requestId": "req_1", "message": {"id": "msg_1", "role": "assistant", "model": "claude-opus-5-6",
                          "content": [], "usage": {"input_tokens": 1000000, "output_tokens": 1000000, "cache_read_input_tokens": 1000000}}}) + "\n"
    for name in ("first.jsonl", "resumed.jsonl"):
        with open(f"{project}/{name}", "w", encoding="utf-8") as out:
            out.write(message)
    long = json.dumps({"type": "assistant", "timestamp": stamp, "requestId": "req_2", "message": {"id": "msg_2", "role": "assistant", "model": "claude-haiku-5-5",
                       "content": [], "usage": {"input_tokens": 200000}}}) + "\n"  # over 100k: 5 times the price, $0.1
    with open(f"{project}/long.jsonl", "w", encoding="utf-8") as out:
        out.write(long)
    record = {"time": int(time.time()), "vendor": "anthropic", "model": "claude-sonnet-5-5", "session": "s-old", "cache": 0, "cost_known": True,
              "account": "acc-test", "account_name": "someone"}
    with open(f"{c.T}/data/usage.jsonl", "w", encoding="utf-8") as out:
        out.write(json.dumps(dict(record, tokens=1200, cost=100.0, input=1000, output=200)) + "\n")     # counted again: $0.004 of tokens
        out.write(json.dumps(dict(record, tokens=120000, cost=0.5, input=100000, output=20000)) + "\n")  # as told
    c.start("--no-global")

    def report() -> dict:
        return (c.ask({"cmd": "usage", "vendor": "anthropic"}).get("data") or [{}])[0]

    c.wait(lambda: (report().get("lifetime") or {}).get("tokens") == 2200000, 20, 0.5)
    data = report()
    today = data.get("today", {})
    check("a message copied into a resumed transcript: once", today.get("tokens") == 2200000 and today.get("answers") == 2, json.dumps(today))
    check("     what is read again from the cache apart", today.get("cache_read") == 1000000, json.dumps(today))
    check("     answers of the model, never called turns", "turns" not in today and "turns" not in data.get("lifetime", {}), json.dumps(data)[:300])
    check("     the price of its model, its cache read price, a long request at its own", abs((today.get("cost_usd") or 0) - 24.3) < 1e-6, json.dumps(today))
    accounts = {a.get("name"): a for a in data.get("by_account", [])}
    mine = accounts.get("someone", {}).get("lifetime", {})
    check("by account: the cost counted twice read at its price", abs(mine.get("cost_usd", 0) - 0.504) < 1e-6 and mine.get("tokens") == 121200
          and mine.get("turns") == 2, json.dumps(mine))
    rest = accounts.get("not attributed", {}).get("lifetime", {})
    check("     what no account holds: shown", rest.get("tokens") == 2200000 - 121200 and abs(rest.get("cost_usd", 0) - (24.3 - 0.504)) < 1e-6, json.dumps(rest))
    sid = c.spawn("first", "hello")
    c.wait(lambda: c.listed(sid).get("state") == "idle", 20)
    shown = json.dumps(c.ask({"cmd": "slash", "session": sid, "text": "/usage"}), ensure_ascii=False)
    check("/usage says what its tokens count", "tokens (no cache read)" in shown, shown[:600])
finally:
    c.clean()
fake_harness.finish()
