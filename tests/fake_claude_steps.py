#!/usr/bin/env python3
# a stand-in for `claude` (stream-json) whose turns have steps: a prompt holding "tool" is written for FAKE_WRITE seconds (no tool), then a tool
# runs for FAKE_TOOL seconds (FAKE_STEPS tools in a row, each logged STEP n); a user message read while a tool runs is taken at the next step
# (logged MIDTURN, told in the final answer), like the queue of Claude Code; a prompt holding "plain" is only written for FAKE_WRITE seconds;
# every prompt read between turns is logged PROMPT.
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

def during(seconds: float, taken: list) -> None:
    # the time of a tool: the user messages written meanwhile, taken (the ones before it stay for the next turn: never read here)
    end = time.time() + seconds
    while time.time() < end:
        if not select.select([sys.stdin], [], [], 0.1)[0]:
            continue
        line = sys.stdin.readline()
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
for line in sys.stdin:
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
    for step in range(STEPS if "tool" in prompt else 0):
        log.write(f"STEP {step + 1}\n")
        log.flush()
        out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "tool_use", "id": f"call-{step + 1}", "name": "Bash", "input": {"command": "sleep"}}], "usage": usage}})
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
