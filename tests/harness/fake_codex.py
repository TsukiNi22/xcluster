#!/usr/bin/env python3
# A stand-in for `codex exec --json <prompt>`: one process a turn
import json
import os
import sys

with open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8") as log:
    log.write("PROMPT " + json.dumps(sys.argv[-1]) + "\n")
    if os.environ.get("FAKE_ARGS"):
        log.write("ARGS " + json.dumps(sys.argv[1:]) + "\n")
print(json.dumps({"type": "thread.started", "thread_id": "thread-1"}), flush=True)
print(json.dumps({"type": "item.completed", "item": {"id": "1", "type": "agent_message", "text": "ok"}}), flush=True)
usage = {"input_tokens": 1, "output_tokens": 1}
if os.environ.get("FAKE_CODEX_USAGE"):  # the OpenAI way (the cached tokens in the input too), and the rollout of the thread as Codex writes it
    usage = {"input_tokens": 1000, "cached_input_tokens": 900, "output_tokens": 50, "reasoning_output_tokens": 20}
    folder = os.path.join(os.environ["CODEX_HOME"], "sessions", "2026", "12", "22")
    os.makedirs(folder, exist_ok=True)
    # as Codex: a resumed thread tells the total of the thread, not of the turn alone
    count = os.path.join(os.environ["CODEX_HOME"], "turns")
    turns = 1
    if "resume" in sys.argv and os.path.exists(count):
        with open(count, encoding="utf-8") as kept:
            turns += int(kept.read())
    with open(count, "w", encoding="utf-8") as kept:
        kept.write(str(turns))
    usage = {name: value * turns for name, value in usage.items()}
    window = lambda used, minutes: {"used_percent": used, "window_minutes": minutes, "resets_at": 4000000000}
    with open(os.path.join(folder, "rollout-2026-12-22T00-00-00-thread-1.jsonl"), "w", encoding="utf-8") as rollout:
        rollout.write(json.dumps({"type": "event_msg", "payload": {"type": "token_count", "info": {"last_token_usage": {"total_tokens": 25080}, "total_token_usage": usage, "model_context_window": 475000},
            "rate_limits": {"primary": window(19.0, 300), "secondary": window(17.0, 10080)}}}) + "\n")
print(json.dumps({"type": "turn.completed", "usage": usage}), flush=True)
