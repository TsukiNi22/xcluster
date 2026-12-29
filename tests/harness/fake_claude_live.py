#!/usr/bin/env python3
# a stand-in for `claude` (stream-json) that works through an update of xcluster. "live work": a background shell (a real child), a Monitor and a
# sub-agent left running, half a line written, its end once <FAKE_T>/go exists. "live perm": a permission asked, its answer logged. Every start and
# every message logged with its pid.
import json
import os
import select
import subprocess
import sys

if "--input-format" not in sys.argv:  # a one-shot call (auth status...): claude answers and ends, it is no agent of a session
    sys.exit(0)
T = os.environ["FAKE_T"]
log = open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8")
SID = "00000000-0000-0000-0000-000000000007"

def note(line: str) -> None:
    log.write(line + "\n")
    log.flush()

def out(event: dict) -> None:
    print(json.dumps(event), flush=True)

def said(text: str) -> dict:
    return {"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": text}], "usage": {"input_tokens": 1, "output_tokens": 1}}}

def turn_end(text: str) -> None:
    out({"type": "result", "subtype": "success", "is_error": False, "result": text, "session_id": SID, "total_cost_usd": 0, "duration_ms": 1, "num_turns": 1,
         "usage": {"input_tokens": 1, "output_tokens": 1}})

def end(text: str) -> None:
    out(said(text))
    turn_end(text)

note(f"PID {os.getpid()}")
out({"type": "system", "subtype": "init", "session_id": SID, "model": "claude-sonnet-5-5", "tools": [], "cwd": os.getcwd()})
rest = ""      # the second half of a line under way
pending = b""  # what was read and not yet a whole line (select tells nothing of what a buffered readline holds)
held = []       # the answers to control requests asked in the middle of that line: claude never writes a line inside another
while True:
    if b"\n" not in pending:
        if not select.select([0], [], [], 0.1)[0]:
            if rest and os.path.exists(f"{T}/go"):
                sys.stdout.write(rest + "\n")
                sys.stdout.flush()
                rest = ""
                for event in held:
                    out(event)
                held = []
                turn_end("done")
            continue
        chunk = os.read(0, 65536)
        if not chunk:
            break
        pending += chunk
        continue
    raw, pending = pending.split(b"\n", 1)
    try:
        msg = json.loads(raw)
    except ValueError:
        continue
    if msg.get("type") == "control_request":
        answer = {"type": "control_response", "response": {"subtype": "success", "request_id": msg.get("request_id"), "response": {}}}
        if rest:
            held.append(answer)
        else:
            out(answer)
        continue
    if msg.get("type") == "control_response":
        note("ANSWERED " + json.dumps(msg.get("response", {})))
        end("permission answered")
        continue
    content = msg.get("message", {}).get("content", "")
    note(f"PROMPT {os.getpid()} " + json.dumps(content))
    text = json.dumps(content)
    if rest:  # given in the middle of the turn: claude takes it at its next step, that turn goes on
        continue
    if "live work" in text:
        shell = subprocess.Popen(["sleep", "600"], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        note(f"CHILD {shell.pid}")
        out({"type": "system", "subtype": "task_started", "task_id": "live-shell", "tool_use_id": "call-shell", "description": "the dev server", "task_type": "local_bash"})
        out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "tool_use", "id": "call-mon", "name": "Monitor",
             "input": {"command": "tail -f log", "description": "watch the log", "persistent": True}}], "usage": {"input_tokens": 1, "output_tokens": 1}}})
        out({"type": "system", "subtype": "task_started", "task_id": "live-monitor", "tool_use_id": "call-mon", "description": "watch the log"})
        out({"type": "system", "subtype": "task_started", "task_id": "live-agent", "tool_use_id": "call-agent", "description": "review the diff", "subagent_type": "general-purpose",
             "is_backgrounded": True})
        line = json.dumps(said("SPLIT-LINE written across the update"))
        sys.stdout.write(line[:len(line) // 2])
        sys.stdout.flush()
        rest = line[len(line) // 2:]
        note("HALF")
    elif "live perm" in text:
        out({"type": "control_request", "request_id": "perm-live", "request": {"subtype": "can_use_tool", "tool_name": "Bash",
             "input": {"command": "rm -rf build", "description": "remove the build folder"}}})
    else:
        end("ok")
