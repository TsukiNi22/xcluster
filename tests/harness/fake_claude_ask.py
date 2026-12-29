#!/usr/bin/env python3
# a stand-in for `claude` (stream-json) whose turn asks the user a question (AskUserQuestion: a can_use_tool control request) and waits for
# its answer; an interrupt ends the turn; every message received is logged
import json, os, select, sys, time
log = open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8")
SID = "00000000-0000-0000-0000-000000000003"

def out(event: dict) -> None:
    print(json.dumps(event), flush=True)

def end(text: str) -> None:
    out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": text}], "usage": {"input_tokens": 1, "output_tokens": 1}}})
    out({"type": "result", "subtype": "success", "is_error": False, "result": text, "session_id": SID, "total_cost_usd": 0, "duration_ms": 1, "num_turns": 1,
         "usage": {"input_tokens": 1, "output_tokens": 1}})

out({"type": "system", "subtype": "init", "session_id": SID, "model": "claude-sonnet-5-5", "tools": [], "cwd": os.getcwd()})
for line in sys.stdin:
    try:
        msg = json.loads(line)
    except ValueError:
        continue
    if msg.get("type") == "control_request":
        log.write("CONTROL " + json.dumps(msg.get("request", {})) + "\n")
        log.flush()
        out({"type": "control_response", "response": {"subtype": "success", "request_id": msg.get("request_id"), "response": {}}})
        continue
    content = json.dumps(msg.get("message", {}).get("content", ""))
    log.write("PROMPT " + content + "\n")
    log.flush()
    if "values to read, not a task" in content:  # a free text of a popup of xcluster to read: its values only
        end('{"The permissions the sessions ask (tools, commands)?": "deny"}' if "refuse them all" in content else "I cannot tell")
        continue
    if "swallow me" in content or "deaf me" in content:  # a turn that never ends: an interrupt answered with no end of turn / never answered
        for other in sys.stdin:
            log.write("PROMPT " + other.strip() + "\n")
            log.flush()
            reply = json.loads(other)
            if "swallow me" in content and reply.get("type") == "control_request" and reply.get("request", {}).get("subtype") == "interrupt":
                out({"type": "control_response", "response": {"subtype": "success", "request_id": reply.get("request_id"), "response": {}}})
                break
        continue
    if "ask me" not in content and "wait me" not in content and "perm me" not in content:
        end("ok")
        continue
    if "perm me" in content:  # a permission of a tool (the autonomous mode decides it): its answer logged, the turn over
        out({"type": "control_request", "request_id": "perm-1", "request": {"subtype": "can_use_tool", "tool_name": "Bash",
             "input": {"command": "rm -rf build", "description": "remove the build folder"}}})
        content = content.replace("perm me", "")
    if "ask me" in content:  # "wait me": a turn that runs until a message or an interrupt (the tool ask of xcluster called meanwhile)
        out({"type": "control_request", "request_id": "ask-1", "request": {"subtype": "can_use_tool", "tool_name": "AskUserQuestion",
             "input": {"questions": [{"question": "Which colour for the logo?", "header": "Colour", "multiSelect": False,
                                      "options": [{"label": "red", "description": "warm"}, {"label": "blue", "description": "calm"}]}]}}})
    waiting = "ask me" not in content and '"perm-1"' not in json.dumps(msg) and "remove the build" not in content
    deadline = time.time() + (6 if waiting else 60)
    while True:  # its answer, or an interrupt; "wait me": its turn over after 6 s (the agent goes on once its tool answered)
        if not select.select([sys.stdin], [], [], max(0.0, deadline - time.time()))[0]:
            if waiting:
                end("waited")
            break
        other = sys.stdin.readline()
        if not other:
            sys.exit(0)
        log.write("PROMPT " + other.strip() + "\n")
        log.flush()
        reply = json.loads(other)
        if reply.get("type") == "control_request":  # answered at once, the turn's end where it was (the tools reloaded meanwhile)
            out({"type": "control_response", "response": {"subtype": "success", "request_id": reply.get("request_id"), "response": {}}})
            if reply.get("request", {}).get("subtype") != "interrupt":
                continue
            end("interrupted")
            break
        if reply.get("type") in ("control_response", "user"):
            end("answered")
            break
