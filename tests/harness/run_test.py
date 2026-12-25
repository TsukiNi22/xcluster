#!/usr/bin/env python3
# Runs one check with a temporary folder of its own (its TMPDIR), removed however it ends; what a killed run left goes at its next one.
# Usage: run_test.py <command> [args...]  (not a test itself: the CMakeLists starts every check through it)
import hashlib
import os
import shutil
import signal
import subprocess
import sys

# One folder per check and build, the same at each run; short: the sockets made under it have a limited path
ROOT = "/tmp/xct-" + hashlib.sha1("\0".join(sys.argv[1:]).encode()).hexdigest()[:10]

def kill_leftovers() -> None:
    """Every process a run of this check left (cores, fake agents): only those whose TMPDIR is in its folder."""
    mark = f"TMPDIR={ROOT}".encode()
    for pid in filter(str.isdigit, os.listdir("/proc")):
        try:
            with open(f"/proc/{pid}/environ", "rb") as environ:
                if any(value == mark or value.startswith(mark + b"/") for value in environ.read().split(b"\0")):
                    os.kill(int(pid), signal.SIGKILL)
        except OSError:
            pass  # gone meanwhile, or not ours

def clean() -> None:
    kill_leftovers()
    shutil.rmtree(ROOT, ignore_errors=True)

def stop(number: int, frame: object) -> None:
    raise SystemExit(128 + number)

signal.signal(signal.SIGTERM, stop)  # the time limit of ctest
signal.signal(signal.SIGINT, stop)
clean()
os.mkdir(ROOT, mode=0o700)
try:
    code = subprocess.run(sys.argv[1:], env={**os.environ, "TMPDIR": ROOT}, check=False).returncode
finally:
    clean()
sys.exit(code if code >= 0 else 128 - code)
