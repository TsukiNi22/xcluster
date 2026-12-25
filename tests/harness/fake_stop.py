#!/usr/bin/env python3
# The processes of an isolated instance of a test, ended by their exact PIDs: each one is found by its own environment (a folder of the
# test in it), never by its command line, so nothing else of the computer is ever signalled (not a test itself: fake_*)
import os
import signal

def ancestors() -> set[int]:
    pids, pid = set(), os.getpid()
    while pid > 1:
        pids.add(pid)
        try:
            with open(f"/proc/{pid}/stat", "rb") as f:
                pid = int(f.read().rsplit(b")", 1)[1].split()[1])
        except (OSError, IndexError, ValueError):
            break
    return pids

def of_instance(pid: int, folder: bytes) -> bool:
    try:
        with open(f"/proc/{pid}/environ", "rb") as f:
            values = [entry.partition(b"=")[2] for entry in f.read().split(b"\0")]
    except OSError:
        return False
    return any(value == folder or value.startswith(folder + b"/") for value in values)

def stop_instance(folder: str, force: bool = False) -> None:
    """Every process started inside the instance of this temporary folder: asked to end (force: killed)."""
    skipped, wanted = ancestors(), os.fsencode(folder)
    for name in os.listdir("/proc"):
        if not name.isdigit() or int(name) in skipped or not of_instance(int(name), wanted):
            continue
        try:
            os.kill(int(name), signal.SIGKILL if force else signal.SIGTERM)
        except OSError:
            continue  # ended meanwhile
