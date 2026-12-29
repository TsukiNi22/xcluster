#!/usr/bin/env python3
# A prompt sent by the web page (and the phone app, the same page) reaches the agent whole: what the agent read is compared with what was posted - one byte to 990 KB, accents, the euro, emoji of
# four bytes and more, combined characters, a flag of a region (its tag letters), the request arriving a byte at a time inside a character, cut in the middle (nothing sent), the same one twice.
# Usage: tests/web/web_prompt_whole.py [path/to/xcluster]   (default: <repository>/xcluster)
"""A prompt of the web page arrives byte for byte."""
import hashlib
import http.cookiejar
import json
import os
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

T = tempfile.mkdtemp(prefix="xc-webwhole-")
BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
FAKE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness", "fake_claude.py")
PORT = 20000 + os.getpid() % 2000
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run",
           XDG_CACHE_HOME=f"{T}/cache", HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", XCLUSTER_DISCOVERY_PORT=str(PORT + 1))
failed = False
jar = http.cookiejar.CookieJar()
web = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(jar))


def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)


def post(path: str, body: object) -> dict:
    request = urllib.request.Request(f"http://127.0.0.1:{PORT}{path}", data=json.dumps(body, ensure_ascii=False).encode(),
        headers={"Content-Type": "application/json", "Origin": f"http://127.0.0.1:{PORT}"})
    with web.open(request, timeout=30) as answer:
        return json.loads(answer.read() or b"{}")


def received() -> list:
    """The text of every prompt the agent read, in order."""
    texts = []
    with open(f"{T}/fake.log", encoding="utf-8") as log:
        for line in log.read().split("\n"):
            if not line.startswith("PROMPT "):
                continue
            try:
                content = json.loads(line[7:])
            except ValueError:
                continue  # being written
            texts.append(content if isinstance(content, str) else "".join(b.get("text", "") for b in content if b.get("type") == "text"))
    return texts


def arrived(text: str, before: int, seconds: float = 40) -> str:
    """The prompt the agent read after the first `before` ones ("" : none in time)."""
    deadline = time.time() + seconds
    while time.time() < deadline:
        texts = received()
        if len(texts) > before:
            return texts[before]
        time.sleep(0.1)
    return ""


def digest(text: str) -> str:
    return f"{len(text.encode())} B {hashlib.sha256(text.encode()).hexdigest()[:12]}"


def whole(name: str, text: str, got: str) -> None:
    # the first prompt of a session may carry the context of xcluster before it
    check(name, got == text or got.endswith("\n\n" + text), f"sent {digest(text)}, read {digest(got)}, ends {got[-60:]!r}")


def raw_post(body: bytes, pieces: list, cut: int | None = None) -> bytes:
    """POST /api/cmd written by hand: the body in the given pieces, or only its first `cut` bytes then the connection closed."""
    cookie = "; ".join(f"{c.name}={c.value}" for c in jar)
    head = (f"POST /api/cmd HTTP/1.1\r\nHost: 127.0.0.1:{PORT}\r\nOrigin: http://127.0.0.1:{PORT}\r\nCookie: {cookie}\r\n"
            f"Content-Type: application/json\r\nContent-Length: {len(body)}\r\nConnection: close\r\n\r\n").encode()
    with socket.create_connection(("127.0.0.1", PORT), timeout=30) as s:
        s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        s.sendall(head)
        if cut is not None:
            s.sendall(body[:cut])
            time.sleep(0.3)
            return b""
        for piece in pieces:
            s.sendall(piece)
            time.sleep(0.02)
        answer = b""
        while chunk := s.recv(1 << 16):
            answer += chunk
        return answer


for folder in ("cfg", "data", "run", "cache", "home", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n[web]\nenabled = true\nport = {PORT}\nhttps = false\napprove = false\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    for _ in range(600):
        if os.path.exists(f"{T}/sock"):
            break
        time.sleep(0.1)
    time.sleep(2)
    pin = json.loads(subprocess.run([BIN, "web", "pin", "--json"], env=ENV, capture_output=True, text=True).stdout or "{}").get("pin", "").replace(" ", "")
    post("/api/login", {"pin": pin, "name": "phone"})
    sid = (post("/api/cmd", {"cmd": "spawn", "cwd": f"{T}/work", "name": "worker"}).get("data") or {}).get("id", "s1")
    time.sleep(1)

    flag = "\U0001F3F4" + "".join(chr(0xE0000 + ord(c)) for c in "gbeng") + "\U000E007F"  # the flag of a region: its letters are tag characters
    letters = "é à ç ù ô € œ “quotes” «guillemets» — … 日本語 😀 👨‍👩‍👧‍👦 e\u0301 a\u0308"
    cases = [("one byte", "a"), ("accents, euro, emoji, combined", letters), ("a flag of a region", f"flag {flag} then é"),
             ("4095 bytes", "x" * 4090 + "é€"), ("4097 bytes", "x" * 4095 + "é"), ("lines and tabs", "first é\n\n\tindented €\nlast ù"),
             ("a code fence inside a line", "see ``` here é\n```\nint é;\n```\nafter €"), ("64 KB", ("é€😀 word " * 5000) + "END é"),
             ("990 KB", "é" * 480000 + "x" * 28000 + " END €")]
    for name, text in cases:
        before = len(received())
        answer = post("/api/cmd", {"cmd": "send", "session": sid, "text": text})
        check(f"{name}: accepted", answer.get("ok") is True, json.dumps(answer)[:200])
        whole(f"{name}: read whole", text, arrived(text, before))

    # the request arriving a piece at a time, every byte of the characters of several bytes apart
    text = "split € é 😀 end"
    body = json.dumps({"cmd": "send", "session": sid, "text": text}, ensure_ascii=False).encode()
    start = body.index("€".encode())
    end = body.index(b" end")
    pieces = [body[:start]] + [body[i:i + 1] for i in range(start, end)] + [body[end:]]
    before = len(received())
    answer = raw_post(body, pieces)
    check("a byte at a time: accepted", b'"ok":true' in answer.replace(b" ", b""), answer[-200:].decode(errors="replace"))
    whole("a byte at a time: read whole", text, arrived(text, before))

    # cut in the middle (the network gone while sending): nothing of it goes to the agent
    before = len(received())
    body = json.dumps({"cmd": "send", "session": sid, "text": "never half of this é" * 200}, ensure_ascii=False).encode()
    raw_post(body, [], cut=len(body) // 2)
    time.sleep(3)
    check("cut in the middle: nothing sent", len(received()) == before, str(received()[before:])[:200])

    # the same one twice: two prompts (never one lost as a repeat)
    before = len(received())
    for _ in range(2):
        post("/api/cmd", {"cmd": "send", "session": sid, "text": "the same é"})
    first = arrived("the same é", before)
    second = arrived("the same é", before + 1)
    joined = first + "\n" + second
    check("sent twice: read twice", joined.count("the same é") == 2, repr(joined[-200:]))
    check("the core alive at the end", core.poll() is None)
finally:
    core.terminate()
    try:
        core.wait(10)
    except subprocess.TimeoutExpired:
        core.kill()
    stop_instance(T, force=True)
sys.exit(1 if failed else 0)
