#!/usr/bin/env python3
# a stand-in for `claude` (stream-json) whose turns block the way a real one can: "block me" runs until $FAKE_T/release exists (a tool that waits
# for the user), "compact me" compacts until then, "silent me" says nothing at all, "late me" ends by itself just as the interrupt reaches it,
# "perm me" asks a permission, "deaf me" answers nothing any more; an interrupt ends a turn; every message received is logged
import json, os, select, sys
log = open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8")
SID = "00000000-0000-0000-0000-%012d" % os.getpid()
RELEASE = os.path.join(os.environ["FAKE_T"], "release")
buffer = b""

def out(event: dict) -> None:
    print(json.dumps(event), flush=True)

def end(text: str, subtype: str = "success", stop: str = "") -> None:
    out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": text}], "usage": {"input_tokens": 1, "output_tokens": 1}}})
    out({"type": "result", "subtype": subtype, "is_error": subtype != "success", "result": text, "session_id": SID, "total_cost_usd": 0, "duration_ms": 1, "num_turns": 1,
         "usage": {"input_tokens": 1, "output_tokens": 1}, **({"stop_reason": stop} if stop else {})})

def read(seconds: float) -> str | None:
    """The next line of stdin within `seconds` ("": none yet), None: closed."""
    global buffer
    if b"\n" not in buffer:
        if not select.select([0], [], [], seconds)[0]:
            return ""
        chunk = os.read(0, 1 << 16)
        if not chunk:
            return None
        buffer += chunk
        if b"\n" not in buffer:
            return ""
    line, buffer = buffer.split(b"\n", 1)
    return line.decode()

def take(line: str) -> dict:
    """A line logged, a control request of xcluster answered."""
    try:
        msg = json.loads(line)
    except ValueError:
        return {}
    if msg.get("type") == "control_request":
        log.write("CONTROL " + json.dumps(msg.get("request", {})) + "\n")
        out({"type": "control_response", "response": {"subtype": "success", "request_id": msg.get("request_id"), "response": {}}})
    elif msg.get("type") == "user":
        log.write("PROMPT " + json.dumps(msg.get("message", {}).get("content", "")) + "\n")
    else:
        log.write("ANSWER " + line + "\n")
    log.flush()
    return msg

def interrupted(msg: dict) -> bool:
    return msg.get("type") == "control_request" and msg.get("request", {}).get("subtype") == "interrupt"

def until_released() -> bool:
    """The turn held until the release file (False: interrupted before)."""
    while not os.path.exists(RELEASE):
        line = read(0.1)
        if line is None:
            sys.exit(0)
        if line and interrupted(take(line)):
            return False
    os.remove(RELEASE)
    return True

out({"type": "system", "subtype": "init", "session_id": SID, "model": "claude-sonnet-5-5", "tools": [], "cwd": os.getcwd()})
while True:
    line = read(3600)
    if line is None:
        break
    msg = take(line) if line else {}
    if msg.get("type") != "user":
        continue
    content = json.dumps(msg.get("message", {}).get("content", ""))
    if "block me" in content:
        if until_released():
            end("released")
        else:
            end("interrupted", "error_during_execution")
    elif "compact me" in content:
        out({"type": "system", "subtype": "status", "status": "compacting"})
        if not until_released():
            end("interrupted", "error_during_execution")
            continue
        out({"type": "system", "subtype": "status", "status": None})
        out({"type": "system", "subtype": "compact_boundary", "compact_metadata": {"trigger": "auto", "pre_tokens": 165000, "post_tokens": 40000}})
        later = read(1.5)  # the turn goes on after it: what waited for its end arrives now
        if later and interrupted(take(later)):
            end("interrupted", "error_during_execution")
        else:
            end("compacted")
    elif "silent me" in content or "late me" in content:
        while True:
            other = read(3600)
            if other is None:
                sys.exit(0)
            if other and interrupted(take(other)):
                break
        if "late me" in content:
            end("done already", "success", "end_turn")
        else:
            end("interrupted", "error_during_execution")
    elif "deaf me" in content:  # nothing answered any more, not even an interrupt: only a forced stop ends it
        while True:
            chunk = os.read(0, 1 << 16)
            if not chunk:
                sys.exit(0)
    elif "perm me" in content and "I allow now" not in content:
        out({"type": "control_request", "request_id": "perm-%d" % os.getpid(), "request": {"subtype": "can_use_tool", "tool_name": "Bash",
             "input": {"command": "rm -rf build", "description": "remove the build folder"}}})
        while True:
            other = read(3600)
            if other is None:
                sys.exit(0)
            if not other:
                continue
            reply = take(other)
            if interrupted(reply):
                end("interrupted", "error_during_execution")
                break
            if reply.get("type") == "control_response":
                end("answered")
                break
    else:
        end("ok")
