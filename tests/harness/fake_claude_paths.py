#!/usr/bin/env python3
# a stand-in for `claude` (stream-json): answers every prompt with a tool Read of the file named by FAKE_PATH (its result naming it too, and
# FAKE_EXTRA when given), then a text (FAKE_TEXT, else done)
import json, os, sys
SID = "00000000-0000-0000-0000-000000000003"
PATH = os.environ.get("FAKE_PATH", "/tmp/none.png")
EXTRA = os.environ.get("FAKE_EXTRA", "")
TEXT = os.environ.get("FAKE_TEXT", "done")  # the answer

def out(message: dict) -> None:
    print(json.dumps(message), flush=True)

out({"type": "system", "subtype": "init", "session_id": SID, "model": "claude-sonnet-5-5", "tools": [], "cwd": os.getcwd(), "skills": [], "slash_commands": []})
for line in sys.stdin:
    try:
        msg = json.loads(line)
    except ValueError:
        continue
    if msg.get("type") != "user":
        continue
    usage = {"input_tokens": 1, "output_tokens": 1}
    out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "tool_use", "id": "call-1", "name": "Read", "input": {"file_path": PATH}}], "usage": usage}})
    out({"type": "user", "message": {"role": "user", "content": [{"type": "tool_result", "tool_use_id": "call-1", "content": "written to " + PATH + (" and " + EXTRA if EXTRA else "")}]}})
    out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": TEXT}], "usage": usage}})
    out({"type": "result", "subtype": "success", "is_error": False, "result": "done", "session_id": SID, "total_cost_usd": 0, "duration_ms": 1, "num_turns": 1, "usage": usage})
