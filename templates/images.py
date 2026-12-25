#!/usr/bin/env python3
# The image generation of xcluster (the MCP tool image_generate), written by xcluster to <data>/image-generate.py: one request
# in XCLUSTER_IMAGE (else on stdin; JSON: provider, model, prompt, size, out, url, workflow, key, timeout), one image written to
# `out` (its extension from what came), one answer on stdout (JSON: ok, path, provider, model, bytes, mime, note | ok false,
# error). The standard library only; the key comes in the environment or on stdin, never on a command line.
# Providers: openai (and any OpenAI-compatible url), xai, google (Imagen, Gemini images), stability, replicate, fal, bfl (FLUX),
# comfyui (a local ComfyUI: its default graph or a workflow of the user), ollama (its image models, experimental).
"""Generate one image with the provider asked and write it to a file."""
import base64
import json
import os
import random
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import uuid

DEFAULTS = {"openai": "gpt-image-2.6-flare", "xai": "grok-imagine-image-2.0", "google": "gemini-3.1-flash-image", "stability": "core",
            "replicate": "black-forest-labs/flux-schnell", "fal": "fal-ai/flux/schnell", "bfl": "flux-pro-1.1", "comfyui": "",
            "ollama": "x/z-image-turbo"}
URLS = {"openai": "https://api.openai.com/v1", "xai": "https://api.x.ai/v1", "google": "https://generativelanguage.googleapis.com",
        "stability": "https://api.stability.ai", "replicate": "https://api.replicate.com", "fal": "https://fal.run", "bfl": "https://api.bfl.ai",
        "comfyui": "http://127.0.0.1:8188", "ollama": "http://localhost:11434"}
DEADLINE = [0.0]

class Failed(Exception):
    """A failure told to the session as it is."""

def left() -> float:
    remaining = DEADLINE[0] - time.time()
    if remaining <= 0:
        raise Failed("timed out")
    return remaining

def http(method: str, url: str, headers: dict | None = None, body: bytes | None = None) -> tuple:
    request = urllib.request.Request(url, data=body, method=method, headers={"User-Agent": "xcluster-images", **(headers or {})})
    try:
        with urllib.request.urlopen(request, timeout=min(120.0, left())) as answer:
            return answer.read(), answer.headers.get("Content-Type", "")
    except urllib.error.HTTPError as error:
        text = error.read().decode("utf-8", "replace")[:600]
        raise Failed(f"{error.code} from {urllib.parse.urlsplit(url).netloc}: {text}") from None
    except (urllib.error.URLError, OSError) as error:
        raise Failed(f"{urllib.parse.urlsplit(url).netloc} not reached: {error}") from None

def post_json(url: str, data: dict, headers: dict | None = None) -> dict:
    raw, _ = http("POST", url, {"Content-Type": "application/json", **(headers or {})}, json.dumps(data).encode())
    return json.loads(raw or b"{}")

def get_json(url: str, headers: dict | None = None) -> dict:
    raw, _ = http("GET", url, headers)
    return json.loads(raw or b"{}")

def fetch(url: str, headers: dict | None = None) -> tuple:
    # an image given by its address (a data: one too)
    if url.startswith("data:"):
        head, _, data = url.partition(",")
        return base64.b64decode(data), head[5:].split(";")[0]
    return http("GET", url, headers)

def size_of(size: str) -> tuple:
    try:
        width, height = (int(part) for part in size.lower().split("x"))
        return max(64, width), max(64, height)
    except ValueError:
        return 1024, 1024

def ratio_of(size: str, allowed: tuple) -> str:
    width, height = size_of(size)
    return min(allowed, key=lambda r: abs(int(r.split(":")[0]) / int(r.split(":")[1]) - width / height))

# providers
def openai_like(req: dict, base: str) -> tuple:
    model = req["model"]
    data = {"model": model, "prompt": req["prompt"], "n": 1}
    if req["provider"] != "xai":
        data["size"] = req["size"]
    if req["provider"] == "xai" or model.startswith("dall-e") or req.get("url"):
        data["response_format"] = "b64_json"
    headers = {"Authorization": "Bearer " + req["key"]} if req.get("key") else {}
    answer = post_json(base.rstrip("/") + "/images/generations", data, headers)
    item = (answer.get("data") or [{}])[0]
    note = item.get("revised_prompt", "")
    if item.get("b64_json"):
        return base64.b64decode(item["b64_json"]), "", note
    if item.get("url"):
        raw, mime = fetch(item["url"])
        return raw, mime, note
    raise Failed("no image in the answer: " + json.dumps(answer)[:400])

def google(req: dict, base: str) -> tuple:
    model, headers = req["model"], {"x-goog-api-key": req["key"]}
    if model.startswith("imagen"):
        answer = post_json(f"{base}/v1beta/models/{model}:predict", {"instances": [{"prompt": req["prompt"]}], "parameters": {
            "sampleCount": 1, "aspectRatio": ratio_of(req["size"], ("1:1", "3:4", "4:3", "9:16", "16:9"))}}, headers)
        item = (answer.get("predictions") or [{}])[0]
        if item.get("bytesBase64Encoded"):
            return base64.b64decode(item["bytesBase64Encoded"]), item.get("mimeType", ""), ""
        raise Failed("no image in the answer (filtered?): " + json.dumps(answer)[:400])
    answer = post_json(f"{base}/v1beta/models/{model}:generateContent", {"contents": [{"parts": [{"text": req["prompt"]}]}],
                       "generationConfig": {"responseModalities": ["TEXT", "IMAGE"]}}, headers)
    note = ""
    for part in ((answer.get("candidates") or [{}])[0].get("content") or {}).get("parts") or []:
        inline = part.get("inlineData") or part.get("inline_data")
        if inline and inline.get("data"):
            return base64.b64decode(inline["data"]), inline.get("mimeType") or inline.get("mime_type", ""), note
        note += part.get("text", "")
    raise Failed("no image in the answer: " + (note or json.dumps(answer)[:400]))

def stability(req: dict, base: str) -> tuple:
    model = req["model"]
    path, fields = ("sd3", {"model": model}) if model.startswith("sd3") else (model, {})
    fields.update(prompt=req["prompt"], output_format="png", aspect_ratio=ratio_of(req["size"], ("1:1", "16:9", "21:9", "2:3", "3:2", "4:5",
                                                                                                    "5:4", "9:16", "9:21")))
    boundary = uuid.uuid4().hex
    body = b"".join(f'--{boundary}\r\nContent-Disposition: form-data; name="{k}"\r\n\r\n{v}\r\n'.encode() for k, v in fields.items())
    body += f"--{boundary}--\r\n".encode()
    raw, mime = http("POST", f"{base}/v2beta/stable-image/generate/{path}", {"Authorization": "Bearer " + req["key"], "Accept": "image/*",
                     "Content-Type": "multipart/form-data; boundary=" + boundary}, body)
    return raw, mime, ""

def replicate(req: dict, base: str) -> tuple:
    headers = {"Authorization": "Bearer " + req["key"]}
    answer = post_json(f"{base}/v1/models/{req['model']}/predictions", {"input": {"prompt": req["prompt"]}}, {**headers, "Prefer": "wait"})
    while answer.get("status") not in ("succeeded", "failed", "canceled"):
        time.sleep(min(2.0, left()))
        answer = get_json((answer.get("urls") or {}).get("get", ""), headers)
    if answer.get("status") != "succeeded":
        raise Failed(f"replicate: {answer.get('status')}: {answer.get('error')}")
    output = answer.get("output")
    url = output[0] if isinstance(output, list) and output else output
    if not isinstance(url, str):
        raise Failed("no image in the answer: " + json.dumps(answer)[:400])
    raw, mime = fetch(url)
    return raw, mime, ""

def fal(req: dict, base: str) -> tuple:
    width, height = size_of(req["size"])
    answer = post_json(f"{base}/{req['model']}", {"prompt": req["prompt"], "image_size": {"width": width, "height": height}, "num_images": 1},
                       {"Authorization": "Key " + req["key"]})
    url = ((answer.get("images") or [{}])[0]).get("url", "")
    if not url:
        raise Failed("no image in the answer: " + json.dumps(answer)[:400])
    raw, mime = fetch(url)
    return raw, mime, ""

def bfl(req: dict, base: str) -> tuple:
    headers = {"x-key": req["key"]}
    width, height = size_of(req["size"])
    answer = post_json(f"{base}/v1/{req['model']}", {"prompt": req["prompt"], "width": width // 32 * 32, "height": height // 32 * 32}, headers)
    polling = answer.get("polling_url") or f"{base}/v1/get_result?id={answer.get('id', '')}"
    while True:
        time.sleep(min(1.5, left()))
        state = get_json(polling, headers)
        status = state.get("status", "")
        if status == "Ready":
            raw, mime = fetch((state.get("result") or {}).get("sample", ""))
            return raw, mime, ""
        if status not in ("Pending", "Queued", "Processing", "Task not found"):
            raise Failed(f"bfl: {status}: {json.dumps(state)[:300]}")

def comfy_graph(req: dict, base: str) -> dict:
    # a workflow of the user (exported in the API format: %prompt% %width% %height% %seed% replaced), else a text-to-image graph
    width, height = size_of(req["size"])
    seed = random.randint(0, 2**31)
    if req.get("workflow"):
        with open(os.path.expanduser(req["workflow"]), encoding="utf-8") as text:
            graph = text.read()
        for key, value in (("%prompt%", json.dumps(req["prompt"])[1:-1]), ("%width%", str(width)), ("%height%", str(height)), ("%seed%", str(seed))):
            graph = graph.replace(key, value)
        return json.loads(graph)
    checkpoint = req["model"]
    if not checkpoint:
        info = get_json(f"{base}/object_info/CheckpointLoaderSimple").get("CheckpointLoaderSimple", {})
        names = ((info.get("input") or {}).get("required") or {}).get("ckpt_name", [[]])[0]
        names = names.get("options", []) if isinstance(names, dict) else names
        if not names:
            raise Failed("ComfyUI has no checkpoint (models/checkpoints): give one in [images] model")
        checkpoint = names[0]
    return {"3": {"class_type": "KSampler", "inputs": {"seed": seed, "steps": 20, "cfg": 7, "sampler_name": "euler", "scheduler": "normal",
                  "denoise": 1, "model": ["4", 0], "positive": ["6", 0], "negative": ["7", 0], "latent_image": ["5", 0]}},
            "4": {"class_type": "CheckpointLoaderSimple", "inputs": {"ckpt_name": checkpoint}},
            "5": {"class_type": "EmptyLatentImage", "inputs": {"width": width, "height": height, "batch_size": 1}},
            "6": {"class_type": "CLIPTextEncode", "inputs": {"text": req["prompt"], "clip": ["4", 1]}},
            "7": {"class_type": "CLIPTextEncode", "inputs": {"text": "", "clip": ["4", 1]}},
            "8": {"class_type": "VAEDecode", "inputs": {"samples": ["3", 0], "vae": ["4", 2]}},
            "9": {"class_type": "SaveImage", "inputs": {"filename_prefix": "xcluster", "images": ["8", 0]}}}

def comfyui(req: dict, base: str) -> tuple:
    queued = post_json(f"{base}/prompt", {"prompt": comfy_graph(req, base), "client_id": uuid.uuid4().hex})
    prompt_id = queued.get("prompt_id", "")
    if not prompt_id:
        raise Failed("ComfyUI refused the graph: " + json.dumps(queued)[:400])
    while True:
        time.sleep(min(1.0, left()))
        history = get_json(f"{base}/history/{prompt_id}").get(prompt_id)
        if not history:
            continue
        for output in (history.get("outputs") or {}).values():
            for image in output.get("images") or []:
                query = urllib.parse.urlencode({"filename": image.get("filename", ""), "subfolder": image.get("subfolder", ""),
                                                "type": image.get("type", "output")})
                raw, mime = http("GET", f"{base}/view?{query}")
                return raw, mime, ""
        if (history.get("status") or {}).get("completed"):
            raise Failed("ComfyUI ended without an image")

def ollama(req: dict, base: str) -> tuple:
    width, height = size_of(req["size"])
    answer = post_json(f"{base}/api/generate", {"model": req["model"], "prompt": req["prompt"], "stream": False, "width": width, "height": height})
    for data in (answer.get("image"), (answer.get("images") or [None])[0], answer.get("response")):
        if isinstance(data, str) and data:
            try:
                raw = base64.b64decode(data, validate=True)
            except ValueError:
                continue
            if extension(raw, ""):
                return raw, "", ""
    raise Failed("no image in the answer (an image model of Ollama: ollama pull x/z-image-turbo): " + json.dumps(answer)[:300])

def extension(raw: bytes, mime: str) -> str:
    if raw.startswith(b"\x89PNG"):
        return "png"
    if raw.startswith(b"\xff\xd8"):
        return "jpg"
    if raw[:4] == b"RIFF" and raw[8:12] == b"WEBP":
        return "webp"
    return {"image/png": "png", "image/jpeg": "jpg", "image/webp": "webp"}.get(mime.split(";")[0].strip(), "")

RUN = {"openai": openai_like, "xai": openai_like, "google": google, "stability": stability, "replicate": replicate, "fal": fal, "bfl": bfl,
       "comfyui": comfyui, "ollama": ollama}

def main() -> int:
    given = os.environ.pop("XCLUSTER_IMAGE", "")
    req = json.loads(given) if given else json.load(sys.stdin)
    provider = req.get("provider", "openai")
    req["model"] = req.get("model") or DEFAULTS.get(provider, "")
    req["size"] = req.get("size") or "1024x1024"
    DEADLINE[0] = time.time() + float(req.get("timeout") or 180)
    try:
        if provider not in RUN:
            raise Failed(f"unknown provider '{provider}': " + ", ".join(RUN))
        raw, mime, note = RUN[provider](req, (req.get("url") or URLS[provider]).rstrip("/"))
        kind = extension(raw, mime)
        if not kind:
            raise Failed(f"the answer is not an image ({mime or 'unknown type'}, {len(raw)} bytes)")
        out = req["out"] if req["out"].endswith("." + kind) else os.path.splitext(req["out"])[0] + "." + kind
        os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
        with open(out, "wb") as image:
            image.write(raw)
        print(json.dumps({"ok": True, "path": out, "provider": provider, "model": req["model"], "bytes": len(raw), "mime": "image/" +
                          ("jpeg" if kind == "jpg" else kind), "note": note[:400]}))
        return 0
    except Failed as error:
        print(json.dumps({"ok": False, "error": str(error), "provider": provider, "model": req["model"]}))
        return 1

if __name__ == "__main__":
    sys.exit(main())
