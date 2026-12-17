#!/usr/bin/env python3
# a stand-in for `claude` (stream-json) that streams its answer slowly: the request told read (message_start: 5 000 tokens of context), then
# FAKE_CHUNKS pieces of 400 characters, one every FAKE_EVERY seconds (~100 tokens each, their usage not told yet), FAKE_PAUSE seconds of
# silence in the middle; then the real output (message_delta: 777 tokens), the message, the result
import json, os, sys, time
SID = "00000000-0000-0000-0000-000000000005"
CHUNKS = int(os.environ.get("FAKE_CHUNKS", "8"))
EVERY = float(os.environ.get("FAKE_EVERY", "0.2"))
PAUSE = float(os.environ.get("FAKE_PAUSE", "4"))
log = open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8")

def out(message: dict) -> None:
    print(json.dumps(message), flush=True)

def stream(event: dict) -> None:
    out({"type": "stream_event", "event": event, "session_id": SID})

out({"type": "system", "subtype": "init", "session_id": SID, "model": "claude-sonnet-5-5", "tools": [], "cwd": os.getcwd(), "skills": [], "slash_commands": []})
for line in sys.stdin:
    try:
        msg = json.loads(line)
    except ValueError:
        continue
    if msg.get("type") != "user":
        continue
    log.write("PROMPT " + json.dumps(msg.get("message", {}).get("content")) + "\n")
    log.flush()
    time.sleep(1.5)  # the request sent, not read yet: the prompt guessed in the context
    stream({"type": "message_start", "message": {"usage": {"input_tokens": 1000, "cache_read_input_tokens": 4000, "output_tokens": 1}}})
    stream({"type": "content_block_start", "index": 0, "content_block": {"type": "text", "text": ""}})
    for n in range(CHUNKS):
        stream({"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": "x" * 400}})
        time.sleep(EVERY)
        if n == CHUNKS // 2 - 1:
            log.write("HALF\n")
            log.flush()
            time.sleep(PAUSE)
    stream({"type": "content_block_stop", "index": 0})
    stream({"type": "message_delta", "delta": {"stop_reason": "end_turn"}, "usage": {"output_tokens": 777}})
    stream({"type": "message_stop"})
    usage = {"input_tokens": 1000, "cache_read_input_tokens": 4000, "output_tokens": 777}
    out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": "x" * (CHUNKS * 400)}], "usage": usage},
         "session_id": SID})
    log.write("DONE\n")
    log.flush()
    time.sleep(PAUSE)
    out({"type": "result", "subtype": "success", "is_error": False, "result": "done", "session_id": SID, "total_cost_usd": 0.01, "duration_ms": 1, "num_turns": 1,
         "usage": usage})
