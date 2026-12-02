#!/usr/bin/env python3
# A claude whose turns use tokens (1000 in, 10000 read from the cache, 200 out: 3000 counted), cost $0.5 each, with the windows of the
# account (5 h at 40 %, 7 d at 10 %) and its turns written in its transcript (~/.claude/projects) like Claude Code.
"""A fake claude with usage."""
import datetime
import json
import os
import sys
import uuid

SESSION = str(uuid.uuid4())
USAGE = {"input_tokens": 1000, "cache_read_input_tokens": 10000, "cache_creation_input_tokens": 0, "output_tokens": 200}
folder = os.path.expanduser("~/.claude/projects/fake-usage")
os.makedirs(folder, exist_ok=True)
transcript = os.path.join(folder, SESSION + ".jsonl")
cost = 0.0
now = int(datetime.datetime.now().timestamp())
print(json.dumps({"type": "system", "subtype": "init", "session_id": SESSION, "model": "claude-sonnet-5-5", "tools": [], "cwd": os.getcwd(), "skills": [], "slash_commands": []}), flush=True)
for line in sys.stdin:
    try:
        msg = json.loads(line)
    except ValueError:
        continue
    if msg.get("type") != "user":
        continue
    cost += 0.5
    mid = "msg_" + uuid.uuid4().hex
    print(json.dumps({"type": "rate_limit_event", "rate_limit_info": {"unifiedWindows": {"five_hour": {"utilization": 0.4, "resets_at": now + 3600},
                      "seven_day": {"utilization": 0.1, "resets_at": now + 3 * 86400}}}}), flush=True)
    message = {"id": mid, "role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": "ok"}], "usage": USAGE}
    with open(transcript, "a", encoding="utf-8") as out:
        out.write(json.dumps({"type": "assistant", "timestamp": datetime.datetime.now(datetime.timezone.utc).isoformat().replace("+00:00", "Z"), "requestId": "req_" + mid,
                              "sessionId": SESSION, "message": message}) + "\n")
    print(json.dumps({"type": "assistant", "message": message}), flush=True)
    print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": "ok", "session_id": SESSION, "total_cost_usd": cost, "duration_ms": 1, "num_turns": 1,
                      "usage": USAGE}), flush=True)
