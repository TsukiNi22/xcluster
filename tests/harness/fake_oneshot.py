#!/usr/bin/env python3
# a stand-in for an agent asked one question (claude -p, codex exec, opencode run, qwen; a description, "Chat about this") or for voice-say: logs its arguments and what its input
# holds, answers a line; asked for a session (stream-json), it is the fake agent of the tests that asks a question (fake_claude_ask.py) or fake_claude.py
import json
import os
import sys

HERE = os.path.dirname(os.path.realpath(__file__))  # started by a link named for each program
args = sys.argv[1:]
if "--input-format" in args and os.environ.get("FAKE_ONESHOT_SESSION"):
    os.execv(sys.executable, [sys.executable, os.path.join(HERE, os.environ["FAKE_ONESHOT_SESSION"]), *args])
text = sys.stdin.read()
with open(os.environ["FAKE_ONESHOT_LOG"], "a", encoding="utf-8") as log:
    log.write(json.dumps({"program": os.path.basename(sys.argv[0]), "args": args, "stdin": text}) + "\n")
if "-o" in args:  # voice-say -o <file>: its sound
    with open(args[args.index("-o") + 1], "wb") as sound:
        sound.write(b"RIFF" + b"\0" * 100)
elif "--output-last-message" in args:  # codex: its answer in that file
    with open(args[args.index("--output-last-message") + 1], "w", encoding="utf-8") as answer:
        answer.write("the answer in its file\n")
elif any(a.startswith("You rewrite a prompt") for a in args):  # improve the prompt: a rewrite, a doubt (DOUBT), a part lost (BREAK)
    masked = text.split("<<<PROMPT\n", 1)[1].rsplit("\nPROMPT>>>", 1)[0]
    if "DOUBT" in masked and "The user answered your questions" not in text:
        result = '<ask>{"questions": [{"question": "Which one?", "header": "Which", "options": [{"label": "First"}, {"label": "Second"}]}]}</ask>'
    elif "BREAK" in masked:
        result = "Better: " + masked.replace("\u27e61\u27e7", "")
    else:
        result = "Better: " + masked
    print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": result, "usage": {"output_tokens": 12}}), flush=True)
elif any(a.startswith("You are the helper of xcluster") for a in args) and text.rstrip().endswith("user: slow one"):
    import time
    def said(event: dict) -> None:
        print(json.dumps({"type": "stream_event", "event": event}), flush=True)
    said({"type": "message_start"})
    said({"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": "part one of a long answer"}})
    time.sleep(120)
elif any(a.startswith("You are the helper of xcluster") for a in args) and text.rstrip().endswith("user: fail one"):
    print(json.dumps({"type": "result", "subtype": "success", "is_error": True, "result": "Claude usage limit reached", "usage": {}}), flush=True)
    sys.exit(1)
elif "stream-json" in args:  # claude streamed (the chat about a question): its answer in events, a little at a time, then its result
    import time
    for piece in ("the answer ", "of the ", "model, streamed in pieces"):
        print(json.dumps({"type": "stream_event", "event": {"type": "content_block_delta", "index": 0, "delta": {"type": "text_delta", "text": piece * 8}}}), flush=True)
        time.sleep(0.6)
    result = "the answer of the model"
    if text.rstrip().endswith("user: please fill"):  # asked to fill: the block of what it fills, the user still sends it
        result += ' <fill>{"answers": [{"question": 1, "pick": ["Blue"]}]}</fill>'
    print(json.dumps({"type": "result", "subtype": "success", "is_error": False, "result": result, "usage": {"output_tokens": 77}}), flush=True)
else:
    print("a warning before its answer")
    print("the answer of the model")
