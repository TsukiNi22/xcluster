#!/usr/bin/env python3
# A claude whose turns use tokens (1000 in, 10000 read from the cache, 200 out: 3000 counted by a model with no list price, input x1,
# cache read x0.1, output x5), cost $0.5 each, with the windows of the
# account (5 h at 40 %, 7 d at 10 %) and its turns written in its transcript (~/.claude/projects) like Claude Code. FAKE_TOOL: each turn
# reads a file (a Read result of 8000 characters) and asks xcluster (an mcp__xcluster__session_list result of 400); FAKE_CONTEXT_USAGE: the
# answer of get_context_usage (a JSON object), else an error.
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
print(json.dumps({"type": "system", "subtype": "init", "session_id": SESSION, "model": "claude-test-1", "tools": [], "cwd": os.getcwd(), "skills": [], "slash_commands": []}), flush=True)
for line in sys.stdin:
    try:
        msg = json.loads(line)
    except ValueError:
        continue
    if msg.get("type") == "control_request" and msg.get("request", {}).get("subtype") == "get_context_usage":
        if os.environ.get("FAKE_CONTEXT_USAGE"):
            print(json.dumps({"type": "control_response", "response": {"subtype": "success", "request_id": msg.get("request_id"),
                              "response": json.loads(os.environ["FAKE_CONTEXT_USAGE"])}}), flush=True)
        else:
            print(json.dumps({"type": "control_response", "response": {"subtype": "error", "request_id": msg.get("request_id"), "error": "Unsupported"}}), flush=True)
        continue
    if msg.get("type") != "user":
        continue
    if os.environ.get("FAKE_CLAUDE_LOG"):  # the prompts received (fake_harness: prompts())
        with open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8") as log:
            log.write("PROMPT " + json.dumps(msg.get("message", {}).get("content")) + "\n")
    if os.environ.get("FAKE_TOOL"):
        for tool, size in (("Read", 8000), ("mcp__xcluster__session_list", 400)):
            use = "toolu_" + uuid.uuid4().hex
            print(json.dumps({"type": "assistant", "message": {"id": "msg_" + uuid.uuid4().hex, "role": "assistant", "model": "claude-test-1",
                              "content": [{"type": "tool_use", "id": use, "name": tool, "input": {}}]}}), flush=True)
            print(json.dumps({"type": "user", "message": {"role": "user", "content": [{"type": "tool_result", "tool_use_id": use, "content": "x" * size}]}}), flush=True)
    cost += 0.5
    mid = "msg_" + uuid.uuid4().hex
    print(json.dumps({"type": "rate_limit_event", "rate_limit_info": {"unifiedWindows": {"five_hour": {"utilization": 0.4, "resets_at": now + 3600},
                      "seven_day": {"utilization": 0.1, "resets_at": now + 3 * 86400}}}}), flush=True)
    message = {"id": mid, "role": "assistant", "model": "claude-test-1", "content": [{"type": "text", "text": "ok"}], "usage": USAGE}
    with open(transcript, "a", encoding="utf-8") as out:
        out.write(json.dumps({"type": "assistant", "timestamp": datetime.datetime.now(datetime.timezone.utc).isoformat().replace("+00:00", "Z"), "requestId": "req_" + mid,
                              "sessionId": SESSION, "message": message}) + "\n")
    print(json.dumps({"type": "assistant", "message": message}), flush=True)
    print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": "ok", "session_id": SESSION, "total_cost_usd": cost, "duration_ms": 1, "num_turns": 1,
                      "usage": USAGE}), flush=True)
