#!/usr/bin/env python3
# The system texts of xcluster (templates/*.md: what the models read at every turn) are generated, compressed without loss, from their
# readable sources (templates/source/*.md) by compress.py of ai-utils (scripts/compress, TsukiNi22/ai-utils); this test fails when a source
# and its generated file are out of sync: compress.py check when it is on this computer ($COMPRESS_PY, else ~/personal_delivery/other/
# ai-utils/scripts/compress/compress.py), else each generated file against the hash its lock holds (a hand edit of a generated file).
# Usage: tests/agent/compress_sync.py [path/to/xcluster]   (the binary is not used)
"""The compressed templates in sync with their sources."""
import hashlib
import json
import os
import subprocess
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "templates")
CONFIG = os.path.join(ROOT, "source", "compress.json")
TOOL = os.environ.get("COMPRESS_PY") or os.path.expanduser("~/personal_delivery/other/ai-utils/scripts/compress/compress.py")
failed = 0

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    print(("ok   " if ok else "FAIL ") + name + ("" if ok else f"  ({detail})"), flush=True)
    failed += 0 if ok else 1

with open(os.path.join(ROOT, "source", "compress.lock.json"), encoding="utf-8") as kept:
    lock = json.load(kept)
check("a lock for every source", sorted(lock) == sorted(f for f in os.listdir(os.path.join(ROOT, "source")) if f.endswith(".md")), str(sorted(lock)))
for name, entry in sorted(lock.items()):
    with open(os.path.join(ROOT, name), encoding="utf-8") as generated:
        digest = hashlib.sha256(generated.read().encode("utf-8")).hexdigest()[:10]
    check(f"{name}: generated as its lock says (never edited by hand: edit templates/source/{name}, then compress.py build)", digest == entry.get("out"), digest)
if os.path.isfile(TOOL):
    run = subprocess.run([sys.executable, TOOL, "--config", CONFIG, "check"], capture_output=True, text=True, timeout=120)
    check("compress.py check: every source in sync with its file", run.returncode == 0, (run.stdout + run.stderr)[-600:])
else:
    print(f"skip compress.py check: {TOOL} not on this computer (the hashes of the generated files checked only)")
print("PASS" if failed == 0 else f"{failed} FAIL")
sys.exit(1 if failed else 0)
