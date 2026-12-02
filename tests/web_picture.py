#!/usr/bin/env python3
# The pictures a tool named in a session (Read(/x.png), [Image: /x.png]), seen from the web page: /api/picture sends one only when the entry
# holds its path, only a picture, never a hidden file, never to a device not logged in.
# Usage: tests/web_picture.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The pictures of the tools, from the web page."""
import http.client
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import urllib.parse

T = tempfile.mkdtemp(prefix="xc-webpic-")
BIN = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "xcluster")
HERE = os.path.dirname(os.path.abspath(__file__))
FAKE = os.path.join(HERE, "fake_claude_paths.py")

def free_ports() -> int:
    # 3 ports in a row free here, under the range a client of this computer takes its port from (one taken: that port of the core not opened)
    for base in range(10000 + os.getpid() % 7000, 17100, 3):
        try:
            with socket.socket() as first, socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as second, socket.socket() as third:
                first.bind(("", base))
                second.bind(("", base + 1))
                third.bind(("", base + 2))
            return base
        except OSError:
            continue
    return 17100

PORT = free_ports()
TTY = PORT + 2
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", XCLUSTER_DISCOVERY_PORT=str(PORT + 1), XCLUSTER_NO_SUPERVISOR="1")
failed = False
cookies = {}

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    # the control socket of the core: what happened, whatever the web access says
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(20)
    s.connect(f"{T}/sock")
    s.sendall((json.dumps(request) + "\n").encode())
    data = b""
    while not data.endswith(b"\n"):
        chunk = s.recv(1 << 20)
        if not chunk:
            break
        data += chunk
    s.close()
    return json.loads(data)

def send(path: str, body: bytes = b"", kind: str = None, port: int = PORT, method: str = "POST", cookie: bool = True) -> tuple:
    # a request as it is, its Content-Type or none: its status, its JSON
    connection = http.client.HTTPConnection("127.0.0.1", port, timeout=30)
    headers = {"Origin": f"http://127.0.0.1:{port}"}
    if kind is not None:
        headers["Content-Type"] = kind
    if cookie:
        headers["Cookie"] = "; ".join(f"{k}={v}" for k, v in cookies.items())
    connection.request(method, path, body=body if method == "POST" else None, headers=headers)
    answer = connection.getresponse()
    data = answer.read()
    for name, value in answer.getheaders():
        if name.lower() == "set-cookie" and cookie:
            pair = value.split(";")[0]
            cookies[pair.split("=")[0]] = pair.split("=", 1)[1]
    connection.close()
    try:
        return answer.status, json.loads(data)
    except ValueError:
        return answer.status, {}

def get(path: str, cookie: bool = True) -> tuple[int, str]:
    # a GET as the page sends it: its status, its type
    connection = http.client.HTTPConnection("127.0.0.1", PORT, timeout=30)
    connection.request("GET", path, headers={"Cookie": "; ".join(f"{k}={v}" for k, v in cookies.items())} if cookie else {})
    answer = connection.getresponse()
    answer.read()
    connection.close()
    return answer.status, answer.getheader("Content-Type", "")

def png(path: str) -> None:
    # a 2x2 picture
    import struct, zlib
    raw = b"".join(b"\x00" + b"\x00\x80\xff" * 2 for _ in range(2))
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
    with open(path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 2, 2, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))

for folder in ("cfg", "data", "run", "cache", "home/.secret", "work"):
    os.makedirs(f"{T}/{folder}")
open(f"{T}/fake.log", "w", encoding="utf-8").close()
SHOT = f"{T}/work/shot.png"
HIDDEN = f"{T}/home/.secret/key.png"
OTHER = f"{T}/work/other.png"
TEXT = f"{T}/work/notes.png"   # a text named like a picture
for picture in (SHOT, HIDDEN, OTHER):
    png(picture)
with open(TEXT, "w", encoding="utf-8") as out:
    out.write("not a picture\n")
ENV.update(FAKE_PATH=SHOT, FAKE_EXTRA=f"{HIDDEN} {TEXT} ~/.secret/key.png")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n[web]\nenabled = true\nport = {PORT}\ntty_port = {TTY}\nhttps = false\napprove = false\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
try:
    for _ in range(100):
        if os.path.exists(f"{T}/sock"):
            break
        time.sleep(0.1)
    time.sleep(2)
    pin = json.loads(subprocess.run([BIN, "web", "pin", "--json"], env=ENV, capture_output=True, text=True).stdout or "{}").get("pin", "").replace(" ", "")
    status, answer = send("/api/login", json.dumps({"pin": pin, "name": "phone"}).encode(), "application/json")
    check("logged in", status == 200 and "xc_web" in cookies, f"{status} {answer}")
    SESSION = (ask({"cmd": "spawn", "cwd": f"{T}/work", "name": "reader"}).get("data") or {}).get("id", "s1")
    time.sleep(1.5)
    ask({"cmd": "send", "session": SESSION, "text": "read it"})
    for _ in range(60):
        entries = ask({"cmd": "read", "session": SESSION}).get("data", {})
        if "done" in json.dumps(entries):
            break
        time.sleep(0.2)
    url = lambda index, path: f"/api/picture?session={SESSION}&index={index}&path={urllib.parse.quote(path)}"
    served = [i for i in range(12) if get(url(i, SHOT))[0] == 200]
    check("the picture a tool named: sent", bool(served), str([get(url(i, SHOT)) for i in range(6)]))
    check("     as a picture", bool(served) and get(url(served[0], SHOT))[1] == "image/png", str(served and get(url(served[0], SHOT))))
    check("a picture no entry names: never", all(get(url(i, OTHER))[0] == 404 for i in range(12)))
    check("a picture of a hidden folder: never (even named)", all(get(url(i, HIDDEN))[0] == 404 and get(url(i, "~/.secret/key.png"))[0] == 404 for i in range(12)))
    check("a text named like a picture: never", all(get(url(i, TEXT))[0] == 404 for i in range(12)))
    check("not logged in: never", all(get(url(i, SHOT), cookie=False)[0] != 200 for i in range(12)))
finally:
    core.terminate()
    try:
        core.wait(timeout=10)
    except subprocess.TimeoutExpired:
        core.kill()
    shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if failed else 0)
