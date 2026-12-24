#!/usr/bin/env python3
# a stand-in for `claude` (stream-json) that hangs on "hang me": it ignores SIGTERM and interrupts, a command of its shell ignores SIGTERM too and
# a second one is detached from it (its own process group and parent); its pids in $FAKE_T/pids
import json, os, signal, subprocess, sys, time
log = open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8")
SID = "00000000-0000-0000-0000-000000000004"

def out(event: dict) -> None:
    print(json.dumps(event), flush=True)

def note(line: str) -> None:
    log.write(line + "\n")
    log.flush()

def end(text: str) -> None:
    out({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": text}], "usage": {"input_tokens": 1, "output_tokens": 1}}})
    out({"type": "result", "subtype": "success", "is_error": False, "result": text, "session_id": SID, "total_cost_usd": 0, "duration_ms": 1, "num_turns": 1,
         "usage": {"input_tokens": 1, "output_tokens": 1}})

note(f"START {os.getpid()}")
out({"type": "system", "subtype": "init", "session_id": SID, "model": "claude-sonnet-5-5", "tools": [], "cwd": os.getcwd()})
for line in sys.stdin:
    try:
        msg = json.loads(line)
    except ValueError:
        continue
    if msg.get("type") == "control_request":
        out({"type": "control_response", "response": {"subtype": "success", "request_id": msg.get("request_id"), "response": {}}})
        continue
    content = json.dumps(msg.get("message", {}).get("content", ""))
    note("PROMPT " + content)
    if "hang me" not in content or "continue" in content.lower():
        end("ok")
        continue
    signal.signal(signal.SIGTERM, signal.SIG_IGN)
    child = subprocess.Popen(["sh", "-c", 'trap "" TERM; while :; do sleep 1; done'], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    # detached: its parent ends at once, a session of its own; its pid written by itself
    detached = os.path.join(os.environ["FAKE_T"], "detached")
    subprocess.run(["sh", "-c", f'setsid sh -c \'echo $$ > "{detached}"; exec sleep 60\' >/dev/null 2>&1 &'], check=False)
    for _ in range(100):
        if os.path.exists(detached) and os.path.getsize(detached) > 0:
            break
        time.sleep(0.05)
    with open(detached, encoding="utf-8") as f:
        survivor = f.read().strip()
    note(f"HUNG {os.getpid()} {child.pid} {survivor}")
    while True:  # nothing read, nothing said any more
        time.sleep(1)
