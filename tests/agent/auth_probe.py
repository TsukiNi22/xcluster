#!/usr/bin/env python3
# The checks of the providers (claude / codex / opencode / ollama / secret-tool) are run once for every instance of the user, never
# again while nothing changes, and a change (a key stored or removed, a credential file written) is seen at once by every instance.
# Two idle instances of their own (same configuration and cache, their own data and socket), each with a terminal and an mcp helper
# attached; the providers are fake programs writing one line per run.
# Usage: tests/agent/auth_probe.py [path/to/xcluster] [--window SECONDS] [--report] [--trace]   (--report: the numbers only, nothing
# asserted; --trace: with --report, three idle sessions and the files / programs the first core opens during the window, by strace)
"""How often the providers are asked by idle instances, their CPU time, and the version of their state."""
import contextlib
import json
import os
import pty
import re
import select
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
from typing import Callable

HERE = os.path.dirname(os.path.abspath(__file__))
REPORT = "--report" in sys.argv
TRACE = "--trace" in sys.argv
WINDOW = int(sys.argv[sys.argv.index("--window") + 1]) if "--window" in sys.argv else 30
ARGS = [a for i, a in enumerate(sys.argv[1:], 1) if not a.startswith("--") and sys.argv[i - 1] != "--window"]
BIN = os.path.abspath(ARGS[0] if ARGS else os.path.join(HERE, "..", "..", "xcluster"))
FAKE = os.path.join(HERE, "..", "harness", "fake_claude_wake.py")
SETTLE = 25
T = tempfile.mkdtemp(prefix="xc-auth-")
CALLS = f"{T}/calls.log"
ENV = {k: v for k, v in os.environ.items() if not k.startswith(("XCLUSTER_", "XDG_", "ANTHROPIC_", "OPENAI_"))}
ENV.update(HOME=f"{T}/home", XCLUSTER_CONFIG_DIR=f"{T}/cfg", XDG_CACHE_HOME=f"{T}/cache", XDG_RUNTIME_DIR=f"{T}/run", FAKE_CLAUDE_LOG=f"{T}/fake.log",
           PATH=f"{T}/bin:/usr/bin:/bin", DBUS_SESSION_BUS_ADDRESS=f"unix:path={T}/no-bus", TERM="xterm-256color", XC_NO_TRANSLATE="1",
           XCLUSTER_NO_SUPERVISOR="1") # the process started is the core itself: its CPU time read, its end certain
PROGRAMS = {
    "claude": f'if [ "$1" != auth ]; then exec "{sys.executable}" "{os.path.abspath(FAKE)}" "$@"; fi\n'
              'record "$@"\necho \'{"loggedIn": true, "authMethod": "claude.ai", "subscriptionType": "max"}\'',
    "codex": 'record "$@"\necho "Logged in using ChatGPT"',
    "opencode": 'record "$@"\necho "2 credentials"',
    "ollama": 'record "$@"\nprintf "NAME ID\\nm1 abc\\n"',
    "secret-tool": 'record "$@"\nfor last; do :; done\ncase "$1" in\n'
                   f'    lookup) cat "{T}/keyring/$last" 2>/dev/null ;;\n'
                   f'    store) cat > "{T}/keyring/$last" ;;\n'
                   f'    clear) rm -f "{T}/keyring/$last" ;;\n'
                   'esac',
}
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def calls() -> list:
    with open(CALLS, encoding="utf-8") as log:
        return log.read().splitlines()

def per_program(lines: list) -> dict:
    out = {name: 0 for name in PROGRAMS}
    for line in lines:
        out[line.split()[0]] += 1
    return out

class Instance:
    def __init__(self, name: str) -> None:
        self.sock = f"{T}/{name}.sock"
        self.env = dict(ENV, XCLUSTER_DATA_DIR=f"{T}/data-{name}", XCLUSTER_SOCKET=self.sock)
        os.makedirs(f"{T}/data-{name}")
        self.trace = f"{T}/{name}.strace"
        tracer = ["strace", "-f", "-qq", "-o", self.trace, "-e", "trace=execve,openat,statx,newfstatat"] if TRACE else []
        self.core = subprocess.Popen(tracer + [BIN, "serve", "--no-global"], env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        self.pid = self.core.pid
        self.terminal = 0
        self.helper = None
        self.build = ""
        for _ in range(600):
            try:
                self.build = self.ask({"cmd": "hello"})["data"]["build"]
                if TRACE: # the core is the child of strace: ended by its own pid, strace then ends
                    with open(f"/proc/{self.core.pid}/task/{self.core.pid}/children", encoding="utf-8") as children:
                        self.pid = int(children.read().split()[0])
                break
            except (OSError, ValueError, KeyError):
                time.sleep(0.1)

    def ask(self, request: dict) -> dict:
        s = socket.socket(socket.AF_UNIX)
        s.settimeout(30)
        s.connect(self.sock)
        s.sendall((json.dumps(request) + "\n").encode())
        data = b""
        while not data.endswith(b"\n"):
            chunk = s.recv(1 << 20)
            if not chunk:
                break
            data += chunk
        s.close()
        return json.loads(data)

    def version(self) -> int:
        return self.ask({"cmd": "sync", "build": self.build})["data"]["version"]

    def account(self, name: str) -> str:
        for row in self.ask({"cmd": "settings_get", "section": "accounts"}).get("data") or []:
            if row.get("key") == f"account_{name}":
                return row.get("value", "")
        return ""

    def attach(self) -> None:
        # what a user keeps open: a terminal (drained, else it blocks) and the mcp helper of an agent
        pid, fd = pty.fork()
        if pid == 0:
            os.execve(BIN, [BIN, "--tty"], self.env)
        self.terminal = pid

        def drain() -> None:
            while True:
                try:
                    if select.select([fd], [], [], 1)[0] and not os.read(fd, 65536):
                        return
                except OSError:
                    return

        threading.Thread(target=drain, daemon=True).start()
        self.helper = subprocess.Popen([BIN, "mcp"], env=self.env, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def cpu(self) -> float:
        # utime + stime of the core (every thread), and of the programs it has run and waited for
        with open(f"/proc/{self.pid}/stat", encoding="utf-8") as stat:
            fields = stat.read().rsplit(")", 1)[1].split()
        return sum(int(fields[i]) for i in (11, 12, 13, 14)) / os.sysconf("SC_CLK_TCK")

    def close(self) -> None:
        if self.terminal:
            os.kill(self.terminal, signal.SIGKILL)
        if self.helper:
            self.helper.kill()
        left = family(self.core.pid) # what it started (under strace: the core too), none may outlive it
        with contextlib.suppress(ProcessLookupError):
            os.kill(self.pid, signal.SIGTERM)
        try:
            self.core.wait(20)
        except subprocess.TimeoutExpired:
            self.core.kill()
        for pid in left:
            with contextlib.suppress(ProcessLookupError):
                os.kill(pid, signal.SIGKILL)
        self.core.wait(20)

def family(root: int) -> list[int]:
    parents = {}
    for name in os.listdir("/proc"):
        if name.isdigit():
            with contextlib.suppress(OSError, ValueError, IndexError), open(f"/proc/{name}/stat", encoding="utf-8", errors="replace") as stat:
                parents[int(name)] = int(stat.read().rsplit(")", 1)[1].split()[1])
    found = [root]
    for pid in found:
        found += [child for child, parent in parents.items() if parent == pid]
    return found[1:]

def within(seconds: float, ready: Callable[[], bool]) -> bool:
    end = time.time() + seconds
    while time.time() < end:
        if ready():
            return True
        time.sleep(0.5)
    return ready()

for folder in ("cfg", "cache", "run", "home", "work", "bin", "keyring"):
    os.makedirs(f"{T}/{folder}")
os.chmod(f"{T}/run", 0o700)
open(CALLS, "w", encoding="utf-8").close()
for program, body in PROGRAMS.items():
    with open(f"{T}/bin/{program}", "w", encoding="utf-8") as script:
        script.write(f'#!/usr/bin/env bash\nrecord() {{ echo "{program} $*" >> "{CALLS}"; }}\n{body}\n')
    os.chmod(f"{T}/bin/{program}", 0o755)
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{T}/bin/claude"\ncodex = "{T}/bin/codex"\nopencode = "{T}/bin/opencode"\n')

instances = []
try:
    instances = [Instance("a"), Instance("b")]
    for instance in instances:
        instance.attach()
        for i in range(3 if TRACE else 0):
            instance.ask({"cmd": "spawn", "cwd": f"{T}/work", "name": f"s{i}", "prompt": "hello"})
    time.sleep(SETTLE)
    first = calls()
    print(f"first check: {per_program(first)}")
    starts, cpus, versions = len(first), [i.cpu() for i in instances], [i.version() for i in instances]
    mark = os.path.getsize(instances[0].trace) if TRACE else 0
    began = time.time()
    time.sleep(WINDOW)
    span = time.time() - began
    again = calls()[starts:]
    used = [(i.cpu() - before) / span * 100 for i, before in zip(instances, cpus)]
    moved = [i.version() - before for i, before in zip(instances, versions)]
    print(f"idle {span:.0f} s: providers started {per_program(again)} ({len(again) / span:.2f}/s), CPU of the cores "
          + " ".join(f"{u:.2f}%" for u in used) + f", version moved {moved}")
    if TRACE:
        with open(instances[0].trace, encoding="utf-8", errors="replace") as trace:
            trace.seek(mark)
            seen = {}
            for line in trace:
                found = re.search(r'(execve|openat|statx|newfstatat)\([^"]*"([^"]*)"', line)
                if found:
                    key = f"{found[1]} {re.sub(r'[0-9]+', 'N', found[2].replace(T, 'T'))}"
                    seen[key] = seen.get(key, 0) + 1
        print(f"traced: {sum(seen.values())} calls in {span:.0f} s")
        for key, count in sorted(seen.items(), key=lambda item: -item[1])[:45]:
            print(f"  {count / span:7.2f}/s  {key}")
    if not REPORT:
        check("one check for both instances: every provider asked once", all(per_program(first)[p] <= 1 for p in ("claude", "codex", "opencode")), str(per_program(first)))
        check("idle: no provider program started again", not again, str(again[:6]))
        check("idle: CPU of each core at most 2% of one core", all(u <= 2 for u in used), str(used))
        check("idle: the version of the state stays", all(m <= 1 for m in moved), str(moved))
        # nothing an interface or a helper asks moves the version (else it reloads, asks again, forever)
        a = instances[0]
        for request in ({"cmd": "sync", "build": a.build}, {"cmd": "providers"}, {"cmd": "settings_get", "section": "accounts"}, {"cmd": "models_policy"},
                        {"cmd": "list"}, {"cmd": "usage"}, {"cmd": "voice_engines"}, {"cmd": "settings_get"}):
            before = a.version()
            for _ in range(3):
                a.ask(request)
            time.sleep(1.5)
            after = a.version()
            check(f"asking {request['cmd']} {request.get('section', '')} moves no version", after - before <= 0, f"{before} -> {after}")
        # a key stored, then removed: seen at once by both
        b = instances[1]
        subprocess.run([BIN, "auth", "login", "openrouter"], env=a.env, input="sk-test\n", text=True, capture_output=True, timeout=60, check=False)
        for name, one in (("a", a), ("b", b)):
            check(f"login seen by instance {name}", within(15, lambda o=one: o.account("openrouter").startswith("ready")), one.account("openrouter"))
        subprocess.run([BIN, "auth", "logout", "openrouter"], env=a.env, text=True, capture_output=True, timeout=60, check=False)
        for name, one in (("a", a), ("b", b)):
            check(f"logout seen by instance {name}", within(15, lambda o=one: o.account("openrouter").startswith("not ready")), one.account("openrouter"))
        # the credential file of an agent written by itself (a login in a terminal of the user): its state read again, once for both
        mark = len(calls())
        os.makedirs(f"{T}/home/.claude")
        with open(f"{T}/home/.claude/.credentials.json", "w", encoding="utf-8") as credentials:
            credentials.write("{}")
        time.sleep(17)
        new = per_program(calls()[mark:])
        check("credential file written: claude asked again, once", new["claude"] == 1, str(new))
        check("      and no other agent", new["codex"] == 0 and new["opencode"] == 0, str(new))
finally:
    for instance in instances:
        instance.close()
sys.exit(1 if failed else 0)
