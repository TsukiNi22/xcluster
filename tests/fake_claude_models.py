#!/usr/bin/env python3
# A stand-in for claude that takes set_model live: a turn "hold" makes one request on the model in use, then waits for <FAKE_T>/go-N before
# each further one, so a change lands in the middle of the turn. Each request: 1M input tokens, told with its model like claude does.
# "sub": a sub-agent makes a request too (haiku, 1M). "quiet": no usage told before the end. FAKE_5H: the share of the 5 h window told.
import json
import os
import select
import sys
import time

SESSION = "00000000-0000-0000-0000-000000000001"
IDS = {"opus": "claude-opus-5-6", "sonnet": "claude-sonnet-5-6", "haiku": "claude-haiku-5-5"}
model = "claude-opus-5-6"
pending = b""
billed = 0.0 # total_cost_usd adds up over the life of the process
log = open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8")

def out(event: dict) -> None:
    print(json.dumps(event), flush=True)

def lines(wait: float) -> list:
    global pending
    if not select.select([0], [], [], wait)[0]:
        return []
    chunk = os.read(0, 65536)
    if not chunk:
        sys.exit(0)
    pending += chunk
    *complete, pending = pending.split(b"\n")
    return [json.loads(line) for line in complete if line.strip()]

def control(message: dict) -> None:
    global model
    request = message.get("request", {})
    if request.get("subtype") != "set_model":
        return
    model = IDS.get(request.get("model"), request.get("model"))
    log.write("SET_MODEL " + str(request.get("model")) + "\n")
    log.flush()
    out({"type": "control_response", "response": {"subtype": "success", "request_id": message.get("request_id"), "response": {}}})

def request() -> None:
    usage = {"input_tokens": 1000000, "output_tokens": 0}
    out({"type": "stream_event", "event": {"type": "message_start", "message": {"model": model, "usage": usage}}})
    out({"type": "assistant", "message": {"role": "assistant", "model": model, "content": [{"type": "text", "text": "step"}], "usage": usage}})
    out({"type": "stream_event", "event": {"type": "message_delta", "usage": {"output_tokens": 0}}})
    out({"type": "stream_event", "event": {"type": "message_stop"}})

def sub_request() -> None:
    message = {"id": "msg-sub", "role": "assistant", "model": IDS["haiku"], "content": [{"type": "text", "text": "inside"}],
               "usage": {"input_tokens": 1000000, "output_tokens": 0}}
    for _ in range(2): # once per block of the message: one request
        out({"type": "assistant", "parent_tool_use_id": "toolu_sub", "message": message})

def turn(text: str) -> None:
    global billed
    out({"type": "system", "subtype": "init", "session_id": SESSION, "model": model, "tools": [], "cwd": os.getcwd(), "skills": [], "slash_commands": []})
    if os.environ.get("FAKE_5H"):
        out({"type": "rate_limit_event", "rate_limit_info": {"unifiedWindows": {"five_hour": {
            "utilization": float(os.environ["FAKE_5H"]), "resets_at": int(time.time()) + 3600}}}})
    if "quiet" not in text:
        request()
    if "sub" in text:
        sub_request()
    if "hold" in text:
        for step in (1, 2):
            while not os.path.exists(os.path.join(os.environ["FAKE_T"], f"go-{step}")):
                for message in lines(0.1):
                    if message.get("type") == "control_request":
                        control(message)
            if step == 1 and "quiet" not in text:
                request()
    billed += 0.5
    out({"type": "result", "subtype": "success", "is_error": False, "result": "ok", "session_id": SESSION, "total_cost_usd": billed, "duration_ms": 1,
         "num_turns": 1, "usage": {"input_tokens": 2000000 if "hold" in text else 1000000, "output_tokens": 0}})

while True:
    for received in lines(1.0):
        if received.get("type") == "control_request":
            control(received)
        elif received.get("type") == "user":
            turn(json.dumps(received.get("message", {}).get("content", "")))
