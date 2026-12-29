#!/usr/bin/env python3
# The app finds the computer on its network: while the web access is open, the core answers its broadcast ("xcluster?", UDP) with
# its name, its port, https and the fingerprint of its authority (the one the app pinned) - never its code; anything else unanswered,
# one answer per address every 0.5 s, [web] discovery = false: silent.
# Usage: tests/control/discovery.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The core found by the app on the LAN."""
import hashlib
import json
import os
import socket
import ssl
import subprocess
import sys
import tempfile
import time
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "harness"))
from fake_stop import stop_instance

BIN = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster")
PORT = 18799
FIND = 18789
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def ask(text: str, wait: float = 1.5) -> dict | None:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(wait)
    s.sendto(text.encode(), ("127.0.0.1", FIND))
    try:
        return json.loads(s.recv(4096))
    except (socket.timeout, ValueError):
        return None
    finally:
        s.close()

def core(folder: str, discovery: bool) -> subprocess.Popen:
    for name in ("cfg", "data", "run", "cache"):
        os.makedirs(f"{folder}/{name}")
    with open(f"{folder}/cfg/config.toml", "w", encoding="utf-8") as config:
        config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                     f'[web]\nenabled = true\nport = {PORT}\nhttps = true\ntty_port = 0\ndiscovery = {"true" if discovery else "false"}\n')
    env = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
    env.update(XCLUSTER_CONFIG_DIR=f"{folder}/cfg", XCLUSTER_DATA_DIR=f"{folder}/data", XCLUSTER_SOCKET=f"{folder}/sock",
               XDG_RUNTIME_DIR=f"{folder}/run", XDG_CACHE_HOME=f"{folder}/cache", XCLUSTER_DISCOVERY_PORT=str(FIND))
    process = subprocess.Popen([BIN, "serve", "--no-global"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(600):
        if os.path.exists(f"{folder}/cfg/web/ca.pem") and os.path.exists(f"{folder}/sock"):
            break
        time.sleep(0.25)
    time.sleep(2)
    return process

def stop(process: subprocess.Popen, folder: str) -> None:
    process.terminate()
    try:
        process.wait(10)
    except subprocess.TimeoutExpired:
        process.kill()
    stop_instance(folder)

T = tempfile.mkdtemp(prefix="xc-discovery-")
one = core(f"{T}/on", True)
try:
    answer = ask("xcluster?")
    check("the broadcast of the app answered", isinstance(answer, dict) and answer.get("app") == "xcluster", json.dumps(answer))
    answer = answer or {}
    check("its port and https told", answer.get("port") == PORT and answer.get("https") is True, json.dumps(answer))
    with open(f"{T}/on/cfg/web/ca.pem", encoding="utf-8") as pem:
        digest = hashlib.sha256(ssl.PEM_cert_to_DER_cert(pem.read())).hexdigest().upper()
    mine = ":".join(digest[i:i + 2] for i in range(0, len(digest), 2))
    check("the fingerprint of its authority (what the app pinned)", answer.get("authority") == mine, f"{answer.get('authority')} != {mine}")
    # F5 of the audit: a new authority only signs the names of this computer, and its certificate stays inside them
    text = subprocess.run(["openssl", "x509", "-noout", "-text", "-in", f"{T}/on/cfg/web/ca.pem"], capture_output=True, text=True, check=False).stdout
    check("its authority limited to names", "Name Constraints" in text and "DNS:localhost" in text, text[-800:])
    signed = subprocess.run(["openssl", "verify", "-CAfile", f"{T}/on/cfg/web/ca.pem", f"{T}/on/cfg/web/cert.pem"], capture_output=True, text=True, check=False)
    check("the certificate served inside its limits", signed.returncode == 0, signed.stdout + signed.stderr)
    check("nothing secret in it (its code)", set(answer) <= {"app", "name", "port", "https", "authority", "version"}, json.dumps(answer))
    check("asked again at once: one answer per address every 0.5 s", ask("xcluster?", 0.3) is None)
    time.sleep(0.6)
    check("anything else unanswered", ask("hello there") is None)
    time.sleep(0.6)
    check("asked again later: answered", ask("xcluster?") is not None)
finally:
    stop(one, f"{T}/on")
two = core(f"{T}/off", False)
try:
    check("[web] discovery = false: silent", ask("xcluster?") is None)
finally:
    stop(two, f"{T}/off")
sys.exit(1 if failed else 0)
