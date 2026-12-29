#!/usr/bin/env python3
# a stand-in for `claude` (stream-json): logs each user message it receives, answers "ok" to it
import json, os, select, signal, subprocess, sys, time
log = open(os.environ["FAKE_CLAUDE_LOG"], "a", encoding="utf-8")
if os.environ.get("FAKE_CLAUDE_STUBBORN"):  # slow to stop (SIGTERM ignored, alive after its input closed): only SIGKILL ends it
    signal.signal(signal.SIGTERM, signal.SIG_IGN)
log.write("ARGV " + json.dumps(sys.argv[1:]) + "\n"); log.flush()
# FAKE_ONESHOT: a one-shot question of xcluster (a summary, a description: -p, plain text in) answered "<FAKE_ONESHOT> <its size>"
if os.environ.get("FAKE_ONESHOT") and "-p" in sys.argv and "--input-format" not in sys.argv:
    asked = sys.stdin.read()
    log.write("ONESHOT " + json.dumps(asked if len(asked) <= 900 else asked[:500] + " ... " + asked[-300:]) + "\n"); log.flush()  # its head (the instructions) and its end
    time.sleep(float(os.environ.get("FAKE_ONESHOT_DELAY", "0")))  # a model that takes its time: stopped before "ONESHOTDONE" when its request is cancelled
    log.write("ONESHOTDONE\n"); log.flush()
    print(os.environ["FAKE_ONESHOT"] + " " + str(len(asked)))
    sys.exit(0)
log.write("MCPENV " + os.environ.get("MCP_TOOL_TIMEOUT", "-") + " " + os.environ.get("CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT", "-") + "\n"); log.flush()  # the timeouts of its MCP calls
log.write("WINDOW " + os.environ.get("CLAUDE_CODE_AUTO_COMPACT_WINDOW", "auto") + "\n"); log.flush()  # its context at most ([sessions] context)
# FAKE_CLAUDE_TRANSCRIPT: its transcript written like claude's (~/.claude/projects/<folder>/<id>.jsonl, uuid / parentUuid chain): a rewind finds its prompts
transcript, leaf = None, None
if os.environ.get("FAKE_CLAUDE_TRANSCRIPT"):
    import uuid
    os.makedirs(os.path.expanduser("~/.claude/projects/fake"), exist_ok=True)
    transcript = os.path.expanduser("~/.claude/projects/fake/00000000-0000-0000-0000-000000000001.jsonl")
    if "--resume-session-at" in sys.argv:
        leaf = sys.argv[sys.argv.index("--resume-session-at") + 1]
    elif os.path.exists(transcript):
        with open(transcript, encoding="utf-8") as old:
            leaf = ([json.loads(x)["uuid"] for x in old if x.strip()] or [None])[-1]

def record(kind: str, content: str | list) -> str:
    global leaf
    me = str(uuid.uuid4())
    with open(transcript, "a", encoding="utf-8") as out:
        out.write(json.dumps({"type": kind, "uuid": me, "parentUuid": leaf, "message": {"role": kind, "content": content}}) + "\n")
    leaf = me
    return me

backlog = []  # what came during a long turn that is not a control request answered at once: read after it, in its order

def control(msg: dict) -> bool:
    # a control request answered at once, even during a turn (set_model: the model of its next request; refused when <FAKE_T>/setmodel.error exists)
    if msg.get("type") != "control_request" or msg.get("request", {}).get("subtype") != "set_model":
        return False
    model = msg["request"].get("model")
    log.write("SET_MODEL " + str(model) + "\n"); log.flush()
    if os.path.exists(os.path.join(os.environ.get("FAKE_T", "/nonexistent"), "setmodel.error")):
        print(json.dumps({"type": "control_response", "response": {"subtype": "error", "request_id": msg.get("request_id"), "error": "Unsupported control request subtype: set_model"}}), flush=True)
    else:
        print(json.dumps({"type": "control_response", "response": {"subtype": "success", "request_id": msg.get("request_id"), "response": {"model": model}}}), flush=True)
    return True

print(json.dumps({"type": "system", "subtype": "init", "session_id": "00000000-0000-0000-0000-000000000001", "model": "claude-sonnet-5-5", "tools": [x for x in os.environ.get("FAKE_CLAUDE_TOOLS", "").split(",") if x], "cwd": os.getcwd(),
    "skills": [x for x in os.environ.get("FAKE_CLAUDE_SKILLS", "").split(",") if x], "slash_commands": [x for x in os.environ.get("FAKE_CLAUDE_COMMANDS", "").split(",") if x],
    "mcp_servers": [{"name": x, "status": "connected"} for x in os.environ.get("FAKE_CLAUDE_MCP", "").split(",") if x]}), flush=True)
while True:
    line = backlog.pop(0) if backlog else sys.stdin.readline()
    if not line:
        break
    try: msg = json.loads(line)
    except ValueError: continue
    if control(msg):
        continue
    if msg.get("type") == "control_request" and msg.get("request", {}).get("subtype") == "initialize":  # never a turn for a real agent: answered as a prompt, it was an "ok" nobody asked at each start (told as a real turn)
        if os.environ.get("FAKE_CLAUDE_MODELS"):  # the models of the account, as Claude Code tells them
            print(json.dumps({"type": "control_response", "response": {"subtype": "success", "request_id": msg.get("request_id"),
                "response": {"models": json.loads(os.environ["FAKE_CLAUDE_MODELS"])}}}), flush=True)
        continue
    if msg.get("type") == "control_request":  # its context by part (FAKE_CONTEXT_USAGE: the answer of get_context_usage, a JSON object), other requests: no turn
        if msg.get("request", {}).get("subtype") == "apply_flag_settings":  # the tool manager: its overlay logged (FLAGS <json>), applied
            log.write("FLAGS " + json.dumps(msg["request"].get("settings", {}), sort_keys=True) + "\n"); log.flush()
            print(json.dumps({"type": "control_response", "response": {"subtype": "success", "request_id": msg.get("request_id")}}), flush=True)
            continue
        if msg.get("request", {}).get("subtype") == "get_context_usage":
            log.write("CONTEXT_ASKED\n"); log.flush()
            if os.environ.get("FAKE_CONTEXT_USAGE"):
                print(json.dumps({"type": "control_response", "response": {"subtype": "success", "request_id": msg.get("request_id"),
                    "response": json.loads(os.environ["FAKE_CONTEXT_USAGE"])}}), flush=True)
            else:
                print(json.dumps({"type": "control_response", "response": {"subtype": "error", "request_id": msg.get("request_id"), "error": "Unsupported control request"}}), flush=True)
        continue
    content = msg.get("message", {}).get("content", "")
    log.write("PROMPT " + json.dumps(content) + "\n"); log.flush()
    if "leave-a-process" in json.dumps(content):  # a process of its own left running, holding its outputs after it ends
        left = subprocess.Popen(["sleep", "120"], stdin=subprocess.DEVNULL, start_new_session=True)
        log.write("LEFT " + str(left.pid) + "\n"); log.flush()
    if transcript:
        record("user", content)
    if "mute" in json.dumps(content):  # nothing answered for a while (sending): the session works, no message yet; an interrupt ends it
        end = time.time() + float(os.environ.get("FAKE_CLAUDE_DELAY", "0"))
        while time.time() < end:
            if not select.select([sys.stdin], [], [], 0.2)[0]:
                continue
            other = sys.stdin.readline()
            if not other:
                break
            log.write("PROMPT " + other.strip() + "\n"); log.flush()
            try: request = json.loads(other)
            except ValueError: continue
            if request.get("type") == "control_request" and request.get("request", {}).get("subtype") == "interrupt":
                print(json.dumps({"type": "control_response", "response": {"subtype": "success", "request_id": request.get("request_id"), "response": {}}}), flush=True)
                break
    elif "ticks" in json.dumps(content):  # a long turn of several requests to the model (its context growing), its control requests answered meanwhile
        end, read = time.time() + float(os.environ.get("FAKE_CLAUDE_DELAY", "0")), 20000
        while time.time() < end:
            read += 5000
            print(json.dumps({"type": "stream_event", "event": {"type": "message_start", "message": {"usage": {"input_tokens": 3, "cache_read_input_tokens": read, "output_tokens": 1}}}}), flush=True)
            print(json.dumps({"type": "stream_event", "event": {"type": "message_stop"}}), flush=True)
            if not select.select([sys.stdin], [], [], 0.5)[0]:
                continue
            request = json.loads(sys.stdin.readline() or "{}")
            if request.get("request", {}).get("subtype") == "get_context_usage":
                log.write("CONTEXT_ASKED_IN_TURN\n"); log.flush()
                print(json.dumps({"type": "control_response", "response": {"subtype": "success", "request_id": request.get("request_id"),
                    "response": json.loads(os.environ.get("FAKE_CONTEXT_USAGE", "{}"))}}), flush=True)
    elif "bgjob" in json.dumps(content):  # a turn ending on a background shell: a step of its wait (a turn of its own), then the shell done
        import threading
        print(json.dumps({"type": "system", "subtype": "task_started", "task_id": "bg1", "tool_use_id": "tb1", "task_type": "local_bash", "description": "long job"}), flush=True)

        def waiting() -> None:
            step = float(os.environ.get("FAKE_BG_STEP", "2"))
            time.sleep(step)
            print(json.dumps({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": "bg step: still waiting"}],
                "usage": {"input_tokens": 1, "output_tokens": 1}}}), flush=True)
            print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": "bg step: still waiting", "session_id": "00000000-0000-0000-0000-000000000001",
                "total_cost_usd": 0, "duration_ms": 1, "num_turns": 1, "usage": {"input_tokens": 1, "output_tokens": 1}}), flush=True)
            time.sleep(step)
            print(json.dumps({"type": "system", "subtype": "task_notification", "task_id": "bg1", "tool_use_id": "tb1", "status": "completed", "summary": "job done"}), flush=True)
        threading.Thread(target=waiting, daemon=True).start()
    elif "hog" in json.dumps(content):  # a command of the session left in the background holding memory (the memory guard's test)
        import subprocess
        hog = subprocess.Popen([sys.executable, "-c", "x = bytearray(int(150e6)); x[::4096] = b'1' * len(x[::4096]); import time; time.sleep(600)"])
        log.write("HOG " + str(hog.pid) + "\n"); log.flush()
    elif "todolist" in json.dumps(content) or "tododone" in json.dumps(content):  # its task list: an item open and one dropped, or all done
        def listed(*items: tuple) -> None:
            print(json.dumps({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "tool_use", "id": f"td{len(items)}",
                "name": "TodoWrite", "input": {"todos": [{"content": text, "status": status, "activeForm": text} for text, status in items]}}],
                "usage": {"input_tokens": 1, "output_tokens": 1}}}), flush=True)
            print(json.dumps({"type": "user", "message": {"role": "user", "content": [{"type": "tool_result", "tool_use_id": f"td{len(items)}", "content": "ok"}]}}), flush=True)
        if "tododone" in json.dumps(content):
            listed(("write code", "completed"), ("write docs", "completed"))
        else:
            listed(("write code", "completed"), ("write docs", "in_progress"), ("run tests", "pending"))
            listed(("write code", "completed"), ("write docs", "in_progress"))
    elif "toolout" in json.dumps(content):  # a thought and a tool whose result has 10 lines (folded in the transcript)
        print(json.dumps({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "thinking", "thinking": "deep thought"},
            {"type": "tool_use", "id": "t1", "name": "Bash", "input": {"command": "seq 10"}}], "usage": {"input_tokens": 1, "output_tokens": 1}}}), flush=True)
        print(json.dumps({"type": "user", "message": {"role": "user", "content": [{"type": "tool_result", "tool_use_id": "t1",
            "content": "\n".join(f"line{n}" for n in range(1, 11))}]}}), flush=True)
    elif "flagged" in json.dumps(content) or "apidown" in json.dumps(content):  # a turn flagged is_error: ended by itself all the same, or failed
        flagged = "flagged" in json.dumps(content)
        text = "all done" if flagged else "API Error: 529 Overloaded"
        print(json.dumps({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": text}], "usage": {"input_tokens": 1, "output_tokens": 1}}}), flush=True)
        end = {"type": "result", "subtype": "error_during_execution", "stop_reason": "end_turn", "errors": ["[ede_diagnostic] result_type=user stop_reason=end_turn"]} if flagged else {
            "type": "result", "subtype": "success", "stop_reason": "stop_sequence", "api_error_status": 529, "result": text}
        print(json.dumps({**end, "is_error": True, "session_id": "00000000-0000-0000-0000-000000000001", "total_cost_usd": 0, "duration_ms": 1, "num_turns": 1,
            "usage": {"input_tokens": 1, "output_tokens": 1}}), flush=True)
        continue
    elif "slow" in json.dumps(content):  # a long turn: a first message at once (the session is working), the end later
        print(json.dumps({"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": "thinking"}], "usage": {"input_tokens": 1, "output_tokens": 1}}}), flush=True)
        end = time.time() + float(os.environ.get("FAKE_CLAUDE_DELAY", "0"))
        while time.time() < end:  # its control requests answered meanwhile (set_model), the rest read after the turn
            if not select.select([sys.stdin], [], [], 0.1)[0]:
                continue
            other = sys.stdin.readline()
            if not other:
                break
            try: request = json.loads(other)
            except ValueError: request = {}
            if not control(request):
                backlog.append(other)
    if os.environ.get("FAKE_CLAUDE_CONTEXT"):  # the context of the request (stream events, like claude): that many tokens read from the cache
        usage = {"input_tokens": 3, "cache_read_input_tokens": int(os.environ["FAKE_CLAUDE_CONTEXT"]), "output_tokens": 1}
        print(json.dumps({"type": "stream_event", "event": {"type": "message_start", "message": {"usage": usage}}}), flush=True)
        print(json.dumps({"type": "stream_event", "event": {"type": "message_stop"}}), flush=True)
    reply = {"type": "assistant", "message": {"role": "assistant", "model": "claude-sonnet-5-5", "content": [{"type": "text", "text": os.environ.get("FAKE_CLAUDE_REPLY", "ok")}], "usage": {"input_tokens": 1, "output_tokens": 1}}}
    if transcript:
        reply["uuid"] = record("assistant", reply["message"]["content"])
    print(json.dumps(reply), flush=True)
    print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": "ok", "session_id": "00000000-0000-0000-0000-000000000001", "total_cost_usd": 0, "duration_ms": 1, "num_turns": 1, "usage": {"input_tokens": 1, "output_tokens": 1}}), flush=True)
if os.environ.get("FAKE_CLAUDE_STUBBORN"):
    time.sleep(600)
