#!/usr/bin/env python3
# a stand-in for `claude` (stream-json) whose turns have steps: a prompt holding "tool" is written for FAKE_WRITE seconds (no tool), then a tool
# runs for FAKE_TOOL seconds (FAKE_STEPS tools in a row, each logged STEP n); a user message read while a tool runs is taken at the next step
# (logged MIDTURN, told in the final answer), like the queue of Claude Code; a prompt holding "plain" is only written for FAKE_WRITE seconds;
# every prompt read between turns is logged PROMPT; a prompt holding "edit" has Edit tools (a file out of its folder) instead of commands,
# "xctool" a tool of xcluster (mcp__xcluster__session_list).
# Its transcript written like claude's (~/.claude/projects/fake/<id>.jsonl): a message read during the tool enqueued (its text only), taken at
# the next step (attachment queued_command, queue-operation remove "absorbed_mid_turn": its uuid); "long": the turn goes on FAKE_LONG s after it
import json, os, select, sys, time
SID = "00000000-0000-0000-0000-000000000004"
WRITE = float(os.environ.get("FAKE_WRITE", "2"))
TOOL = float(os.environ.get("FAKE_TOOL", "4"))
STEPS = int(os.environ.get("FAKE_STEPS", "1"))  # the tools of a turn holding "tool", one after the other (each one a step)
LONG = float(os.environ.get("FAKE_LONG", "0"))
TRANSCRIPT = os.path.expanduser(f"~/.claude/projects/fake/{SID}.jsonl")
os.makedirs(os.path.dirname(TRANSCRIPT), exist_ok=True)

def record(entry: dict) -> None:
    with open(TRANSCRIPT, "a", encoding="utf-8") as out:
        out.write(json.dumps(entry) + "\n")
log = open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8")
usage = {"input_tokens": 1, "output_tokens": 1}

def out(message: dict) -> None:
    print(json.dumps(message), flush=True)

def text_of(message: dict) -> str:
    content = message.get("message", {}).get("content", "")
    return content if isinstance(content, str) else "".join(b.get("text", "") for b in content if isinstance(b, dict))

def say(text: str) -> None:
    out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": text}], "usage": usage}})

PENDING = [b""]  # what was read from stdin and not used yet (select never sees what a buffered readline already took)

def read_line(timeout: float | None) -> str | None:
    """The next line of stdin within timeout (None: blocking), "" at its end, None: none yet."""
    while b"\n" not in PENDING[0]:
        if timeout is not None and not select.select([sys.stdin.fileno()], [], [], timeout)[0]:
            return None
        chunk = os.read(sys.stdin.fileno(), 65536)
        if not chunk:
            return ""
        PENDING[0] += chunk
    line, PENDING[0] = PENDING[0].split(b"\n", 1)
    return line.decode("utf-8", "replace") + "\n"

def during(seconds: float, taken: list) -> None:
    # the time of a tool: the user messages written meanwhile, taken (the ones before it stay for the next turn: never read here)
    end = time.time() + seconds
    while time.time() < end:
        line = read_line(0.1)
        if line is None:
            continue
        if not line:
            return
        try:
            message = json.loads(line)
        except ValueError:
            continue
        if message.get("type") == "user":
            taken.append(text_of(message))
            uuids.append(message.get("uuid", ""))
            record({"type": "queue-operation", "operation": "enqueue", "sessionId": SID, "content": taken[-1]})
            log.write("MIDTURN " + taken[-1] + "\n")
            log.flush()

out({"type": "system", "subtype": "init", "session_id": SID, "model": "claude-sonnet-5-5", "tools": [], "cwd": os.getcwd(), "skills": [], "slash_commands": []})
while line := read_line(None):
    try:
        msg = json.loads(line)
    except ValueError:
        continue
    if msg.get("type") != "user":
        continue
    prompt = text_of(msg)
    log.write("PROMPT " + prompt + "\n")
    log.flush()
    taken, uuids = [], []
    record({"type": "user", "uuid": msg.get("uuid", ""), "message": {"role": "user", "content": prompt}})
    if "tool" in prompt or "plain" in prompt:
        say("writing")
        time.sleep(WRITE)
    # "edit": its tools edit a file of a project (out of its folder), else a command
    tool = {"name": "Edit", "input": {"file_path": "/elsewhere/project/main.c", "old_string": "a", "new_string": "b"}} if "edit" in prompt else {"name": "Bash", "input": {"command": "sleep"}}
    if "xctool" in prompt:  # a tool of xcluster called directly
        tool = {"name": "mcp__xcluster__session_list", "input": {}}
    for step in range(STEPS if "tool" in prompt else 0):
        log.write(f"STEP {step + 1}\n")
        log.flush()
        out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "tool_use", "id": f"call-{step + 1}", **tool}], "usage": usage}})
        first = len(taken)
        during(TOOL, taken)
        out({"type": "user", "message": {"role": "user", "content": [{"type": "tool_result", "tool_use_id": f"call-{step + 1}", "content": "slept"}]}})
        for text, uuid in zip(taken[first:], uuids[first:]):  # the next step: taken
            record({"type": "attachment", "attachment": {"type": "queued_command", "prompt": text, "source_uuid": uuid}})
            record({"type": "queue-operation", "operation": "remove", "sessionId": SID, "content": text, "reason": "absorbed_mid_turn", "commandUuid": uuid})
    if "long" in prompt:
        say("still at it")
        time.sleep(LONG)
    say("saw: " + " | ".join(taken) if taken else "done")
    out({"type": "result", "subtype": "success", "is_error": False, "result": "done", "session_id": SID, "total_cost_usd": 0, "duration_ms": 1, "num_turns": 1, "usage": usage})
