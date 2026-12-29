#!/usr/bin/env python3
# The image generation of the sessions ([images], the MCP tool image_generate): off by default (refused, not a tool of a
# sub-session), on: made now when ask is off (its file in the folder of the images, or out in the folder of the session, never
# elsewhere; written down in images/log.jsonl), the providers through a fake server (an OpenAI-compatible one without a key,
# Google with its key, a local ComfyUI, Ollama), a failure of the provider told, ask on (the user decides: Allow -> the path told
# back to the session, Deny -> refused), max_per_day. The providers are a fake HTTP server of this script.
# Usage: tests/desktop/images.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The image generation of the sessions."""
import base64
import json
import os
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8DwHwAFBQIAX8jx0gAAAABJRU5ErkJggg==")
SEEN: list = []

class Fake(BaseHTTPRequestHandler):
    # the providers: what each one answers, what was asked written down in SEEN
    def log_message(self, format: str, *args: object) -> None:  # quiet
        pass

    def reply(self, body: bytes, kind: str = "application/json", code: int = 200) -> None:
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def json(self, data: object, code: int = 200) -> None:
        self.reply(json.dumps(data).encode(), code=code)

    def do_GET(self) -> None:
        SEEN.append({"method": "GET", "path": self.path, "headers": dict(self.headers)})
        if self.path.startswith("/object_info/CheckpointLoaderSimple"):
            self.json({"CheckpointLoaderSimple": {"input": {"required": {"ckpt_name": [["model-a.safetensors"]]}}}})
        elif self.path.startswith("/history/p1"):
            self.json({"p1": {"outputs": {"9": {"images": [{"filename": "x.png", "subfolder": "", "type": "output"}]}}, "status": {"completed": True}}})
        elif self.path.startswith("/view?"):
            self.reply(PNG, "image/png")
        else:
            self.json({"error": "not found"}, 404)

    def do_POST(self) -> None:
        body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", "0"))) or b"{}")
        SEEN.append({"method": "POST", "path": self.path, "headers": dict(self.headers), "body": body})
        if "fail" in json.dumps(body):
            self.json({"error": {"message": "content refused"}}, 400)
        elif self.path == "/v1/images/generations":
            self.json({"data": [{"b64_json": base64.b64encode(PNG).decode(), "revised_prompt": "a fox, revised"}]})
        elif self.path.endswith(":generateContent"):
            self.json({"candidates": [{"content": {"parts": [{"inlineData": {"data": base64.b64encode(PNG).decode(), "mimeType": "image/png"}}]}}]})
        elif self.path.endswith(":predict"):
            self.json({"predictions": [{"bytesBase64Encoded": base64.b64encode(PNG).decode(), "mimeType": "image/png"}]})
        elif self.path == "/prompt":
            self.json({"prompt_id": "p1"})
        elif self.path == "/api/generate":
            self.json({"model": body.get("model"), "image": base64.b64encode(PNG).decode(), "done": True})
        else:
            self.json({"error": "not found"}, 404)

server = ThreadingHTTPServer(("127.0.0.1", 0), Fake)
threading.Thread(target=server.serve_forever, daemon=True).start()
URL = f"http://127.0.0.1:{server.server_port}"
c = Core("images", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude.py", enabled=True)
c.env.pop("DBUS_SESSION_BUS_ADDRESS", None)  # the key in credentials.json of the test, never the keyring of the user

def data(request: dict) -> dict:
    return c.ask(request).get("data") or {}

def refused(answer: dict) -> bool:
    return not answer.get("ok", True) or "error" in answer

def sub(owner: str, **args: object) -> dict:
    return c.ask({"cmd": "image_generate", "origin": "sub", "owner": owner, "tool": "image_generate", **args})

def setting(key: str, value: str) -> dict:
    return c.ask({"cmd": "settings_set", "section": "images", "key": key, "value": value, "confirmed": True})

def png(path: str) -> bool:
    if not os.path.isfile(path):
        return False
    with open(path, "rb") as image:
        return image.read(4) == b"\x89PNG"

def log() -> list:
    path = f"{c.T}/data/images/log.jsonl"
    if not os.path.exists(path):
        return []
    with open(path, encoding="utf-8") as text:
        return [json.loads(line) for line in text if line.strip()]

def said() -> list:
    return [json.loads(p) if p.startswith('"') else p for p in c.prompts()]

answered: set = set()

def core_ask(session: str) -> dict:
    perms = (data({"cmd": "status", "session": session}) or {}).get("permissions", [])
    return next((p for p in perms if p.get("request_id", "").startswith("core-") and p["request_id"] not in answered), {})

def answer(label: str, session: str) -> None:
    ask = core_ask(session)
    answered.add(ask["request_id"])
    c.ask({"cmd": "allow", "session": session, "request_id": ask["request_id"], "answers": {ask["questions"][0]["question"]: label}})

try:
    c.start()
    worker = c.spawn("worker")
    check("off by default: refused", refused(sub(worker, prompt="a fox")) and "off" in sub(worker, prompt="a fox").get("error", ""))
    check("      not a tool of a sub-session", "image_generate" not in data({"cmd": "sub_tools", "origin": "sub", "owner": worker}).get("tools", []))

    for key, value in (("enabled", "true"), ("ask", "false"), ("url", URL + "/v1")):
        setting(key, value)
    check("on: a tool of a sub-session", "image_generate" in data({"cmd": "sub_tools", "origin": "sub", "owner": worker}).get("tools", []))
    made = data({"cmd": "image_generate", "origin": "sub", "owner": worker, "tool": "image_generate", "prompt": "a red fox"})
    check("ask off: made now, in the folder of the images", png(made.get("path", "")) and made["path"].startswith(f"{c.T}/data/images/")
          and "red-fox" in made["path"] and made.get("provider") == "openai" and made.get("model") == "gpt-image-2.6-flare", str(made))
    asked = next((s for s in reversed(SEEN) if s["path"] == "/v1/images/generations"), {})
    check("      an OpenAI-compatible url: no key sent, the prompt and the size", "authorization" not in {k.lower() for k in asked.get("headers", {})}
          and asked.get("body", {}).get("prompt") == "a red fox" and asked.get("body", {}).get("size") == "1024x1024", str(asked)[:300])
    check("      the note of the provider", made.get("note") == "a fox, revised", str(made))
    check("      written down in images/log.jsonl", bool(log()) and log()[-1].get("ok") is True and log()[-1].get("session") == worker, str(log())[-300:])
    made = data({"cmd": "image_generate", "origin": "sub", "owner": worker, "tool": "image_generate", "prompt": "a fox", "out": "pics/fox.png"})
    check("out: a file in the folder of the session", made.get("path") == f"{c.T}/work/pics/fox.png" and png(made["path"]), str(made))
    check("      elsewhere: refused", refused(sub(worker, prompt="a fox", out="/tmp/xc-images-out.png")) and not os.path.exists("/tmp/xc-images-out.png"))
    check("      out of it by ..: refused", refused(sub(worker, prompt="a fox", out="../home/escape.png")) and not os.path.exists(f"{c.T}/home/escape.png"))
    failed = sub(worker, prompt="fail please")
    check("a failure of the provider: told", refused(failed) and "content refused" in failed.get("error", ""), str(failed)[:300])
    check("      written down too", log()[-1].get("ok") is False)

    setting("provider", "comfyui")
    setting("url", URL)
    made = data({"cmd": "image_generate", "origin": "mcp", "prompt": "a castle"})
    graph = next((s for s in reversed(SEEN) if s["path"] == "/prompt"), {}).get("body", {}).get("prompt", {})
    check("comfyui: its graph (the first checkpoint, the prompt), the image of its history", png(made.get("path", ""))
          and graph.get("4", {}).get("inputs", {}).get("ckpt_name") == "model-a.safetensors" and graph.get("6", {}).get("inputs", {}).get("text") == "a castle",
          str(made) + str(graph)[:200])
    setting("provider", "ollama")
    made = data({"cmd": "image_generate", "origin": "mcp", "prompt": "a lake", "size": "512x768"})
    asked = next((s for s in reversed(SEEN) if s["path"] == "/api/generate"), {}).get("body", {})
    check("ollama: its image model, the size", png(made.get("path", "")) and asked.get("model") == "x/z-image-turbo" and asked.get("width") == 512
          and asked.get("height") == 768, str(asked))
    setting("provider", "google")
    setting("url", "")
    check("google without its key: refused, how to give it", "auth login google" in c.ask({"cmd": "image_generate", "origin": "mcp", "prompt": "x"}).get("error", ""))
    setting("url", URL)
    with open(f"{c.T}/cfg/credentials.json", "w", encoding="utf-8") as out:
        json.dump({"google": "test-google-key"}, out)
    made = data({"cmd": "image_generate", "origin": "mcp", "prompt": "a hill", "size": "1024x1024"})
    asked = next((s for s in reversed(SEEN) if s["path"].endswith(":generateContent")), {})
    check("google: its default image model (Gemini), the key in a header", png(made.get("path", "")) and "/gemini-" in asked.get("path", "")
          and {k.lower(): v for k, v in asked.get("headers", {}).items()}.get("x-goog-api-key") == "test-google-key", str(asked)[:300])
    setting("model", "imagen-4.0-generate-001")
    made = data({"cmd": "image_generate", "origin": "mcp", "prompt": "a tree", "size": "1600x900"})
    asked = next((s for s in reversed(SEEN) if s["path"].endswith(":predict")), {})
    check("google: Imagen, its key in a header, an aspect ratio", png(made.get("path", "")) and {k.lower(): v for k, v in asked.get("headers", {}).items()}.get("x-goog-api-key") == "test-google-key"
          and asked.get("body", {}).get("parameters", {}).get("aspectRatio") == "16:9", str(asked)[:300])
    check("      the key never in the log", "test-google-key" not in json.dumps(log()))
    setting("model", "")

    setting("provider", "openai")
    setting("url", URL + "/v1")
    setting("ask", "true")
    asked = data({"cmd": "image_generate", "origin": "sub", "owner": worker, "tool": "image_generate", "prompt": "a blue whale"})
    check("ask on: the user asked first", "asked" in asked and c.wait(lambda: bool(core_ask(worker)), 10), str(asked))
    check("      the prompt beside Allow", "a blue whale" in json.dumps(core_ask(worker)), json.dumps(core_ask(worker))[:400])
    answer("Allow", worker)
    check("      Allow: made, its path told back", c.wait(lambda: any("[reply] the user allowed the image: made by openai/gpt-image-2.6-flare" in p
          and "blue-whale" in p for p in said()), 20), str(said())[-300:])
    sub(worker, prompt="a green whale")
    c.wait(lambda: bool(core_ask(worker)), 10)
    count = len(log())
    answer("Deny", worker)
    check("      Deny: refused, none made", c.wait(lambda: any("[reply] the user refused the image" in p for p in said()), 20) and len(log()) == count)

    setting("max_per_day", str(sum(1 for line in log() if line.get("ok"))))
    check("max_per_day: past it, refused", "used up" in sub(worker, prompt="one more").get("error", ""))
    check("the core alive", c.core is not None and c.core.poll() is None)
finally:
    c.clean()
    server.shutdown()
fake_harness.finish()
