#!/usr/bin/env python3
# The Android app builds (its Java compiles: a broken one stays on the phones at its old version, without its notification icons) and
# holds what its notifications need: the status bar mask at every density (alpha), the coloured large icon, the version given.
# Then the app of this computer: xcluster app tells it is missing, a core of a new version builds it by itself ([web] app), the web access
# serves it (/app.apk, /api/version), xcluster app tells it built; a signing key of the old name (claude-cluster) still signs it.
# Skipped without the Android SDK. Usage: tests/desktop/android_app.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The apk built, with its notification icons; built by a core, served by the web access."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
import urllib.request
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "xcluster"))
OUT = tempfile.mkdtemp(prefix="xc-apk-")
T = tempfile.mkdtemp(prefix="xc-apkcore-")
FAKE = os.path.join(HERE, "..", "harness", "fake_claude.py")
PORT = 28300 + os.getpid() % 1500
SDK = os.environ.get("ANDROID_HOME") or os.environ.get("ANDROID_SDK_ROOT") or os.path.expanduser("~/Android/Sdk")
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           XDG_CONFIG_HOME=f"{T}/home/.config", XDG_DATA_HOME=f"{T}/home/.local/share", HOME=f"{T}/home", ANDROID_HOME=SDK, XCLUSTER_TEST="1",
           XCLUSTER_NO_SUPERVISOR="1", XCLUSTER_DISCOVERY_PORT=str(PORT + 1))
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"  ({detail})" if detail and not ok else ""), flush=True)

def trace_report() -> None:
    """A crash report names where the app stopped, never the text of an error (it may quote a conversation)."""
    work = f"{OUT}/trace"
    os.makedirs(f"{work}/classes")
    with open(f"{work}/BuildConfig.java", "w", encoding="utf-8") as stub:
        stub.write('package com.xcluster.app; public final class BuildConfig { public static final String VERSION = "0"; }\n')
    with open(f"{work}/Trace.java", "w", encoding="utf-8") as main:
        main.write('package com.xcluster.app; public final class Trace { public static void main(String[] a) { System.out.print(Crashes.trace('
                   'new RuntimeException("the secret of a session", new IllegalStateException("its other secret")))); } }\n')
    android = sorted((n for n in os.listdir(f"{SDK}/platforms") if n.startswith("android-")), key=lambda v: [int(x) for x in re.findall(r"\d+", v)])[-1]
    jar = f"{SDK}/platforms/{android}/android.jar"
    made = subprocess.run(["javac", "-nowarn", "-classpath", jar, "-d", f"{work}/classes", f"{HERE}/../../android/src/com/xcluster/app/Crashes.java",
                           f"{work}/BuildConfig.java", f"{work}/Trace.java"], capture_output=True, text=True, timeout=120)
    ran = subprocess.run(["java", "-cp", f"{work}/classes:{jar}", "com.xcluster.app.Trace"], capture_output=True, text=True, timeout=60)
    out = ran.stdout
    check("a crash report: the errors and their frames", "java.lang.RuntimeException" in out and "caused by java.lang.IllegalStateException" in out and "at com.xcluster.app.Trace.main" in out,
          made.stderr[-500:] + ran.stderr[-500:] + out[:300])
    check("     never their messages", "secret" not in out, out[:300])

for folder in ("cfg", "data", "run", "cache", "home/.config/xcluster/android", "work"):
    os.makedirs(f"{T}/{folder}")
status = subprocess.run([BIN, "app"], env=ENV, capture_output=True, text=True, timeout=30)
if "missing: " in status.stdout:  # no Android SDK, JDK, zip or ImageMagick here
    print("skip: " + status.stdout.strip())
    sys.exit(0)
check("xcluster app: none built yet", status.returncode == 1 and "no Android app built on this computer" in status.stdout, status.stdout)
# a key made by claude-cluster 1.x (its own password): the build signs with it, the phones keep updating
KEY = f"{T}/home/.config/xcluster/android/release.jks"
subprocess.run(["keytool", "-genkeypair", "-keystore", KEY, "-alias", "claude-cluster", "-keyalg", "EC", "-groupname", "secp256r1", "-validity", "100",
                "-storepass", "claude-cluster", "-keypass", "claude-cluster", "-dname", "CN=claude-cluster"], capture_output=True, timeout=60)

build = subprocess.run(["bash", f"{HERE}/../../android/build.sh", "9.8.7", BIN, OUT], env=ENV, capture_output=True, text=True, timeout=900)
if "skip the Android app" in build.stdout:
    print("skip: " + build.stdout.strip())
    sys.exit(0)
apk = f"{OUT}/xcluster.apk"
check("built (its Java compiles)", build.returncode == 0 and os.path.exists(apk), (build.stdout + build.stderr)[-1500:])
if os.path.exists(apk):
    names = zipfile.ZipFile(apk).namelist()
    for density in ("mdpi", "hdpi", "xhdpi", "xxhdpi", "xxxhdpi"):
        check(f"the status bar icon ({density})", any(n.startswith(f"res/drawable-{density}") and n.endswith("/ic_stat.png") for n in names))
    check("the large icon (the coloured logo)", any(n.endswith("/ic_large.png") for n in names))
    check("its code", "classes.dex" in names)
    with open(f"{OUT}/version.txt", encoding="utf-8") as version:
        check("its version told to the phones", version.read().strip() == "9.8.7")
    tools = sorted(os.listdir(f"{SDK}/build-tools"), key=lambda v: [int(x) if x.isdigit() else 0 for x in re.split(r"[.-]", v)])[-1]
    aapt = [f"{SDK}/build-tools/{tools}/aapt2", "dump"]
    permissions = subprocess.run(aapt + ["permissions", apk], capture_output=True, text=True, timeout=60).stdout
    check("the network coming back told to it (ACCESS_NETWORK_STATE)", "android.permission.ACCESS_NETWORK_STATE" in permissions, permissions)
    tree = subprocess.run(aapt + ["xmltree", "--file", "AndroidManifest.xml", apk], capture_output=True, text=True, timeout=60).stdout
    check("its crashes kept from every entry (the application class)", '".App"' in tree or "com.xcluster.app.App" in tree, tree[-800:])
    trace_report()
    signer = subprocess.run([f"{SDK}/build-tools/{tools}/apksigner", "verify", "--print-certs", apk], capture_output=True, text=True, timeout=60)
    check("     signed by the key of the old name", "CN=claude-cluster" in signer.stdout, (signer.stdout + signer.stderr)[-500:])

# --- the app of this computer: built by a core of a new version, served by its web access
VERSION = re.search(r"\d+\.\d+\.\d+", subprocess.run([BIN, "--version"], env=ENV, capture_output=True, text=True, timeout=30).stdout).group(0)
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = false\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n[web]\nenabled = true\nport = {PORT}\ntty_port = 0\nhttps = false\napprove = false\n')
core = subprocess.Popen([BIN, "serve", "--no-global"], env=dict(ENV, XCLUSTER_APP_AUTO="1"), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=f"{T}/work")
try:
    built = f"{T}/data/app/version.txt"
    end = time.time() + 300
    while time.time() < end and not (os.path.exists(built) and open(built, encoding="utf-8").read().strip() == VERSION):
        time.sleep(0.5)
    check("a core of a new version builds its app by itself", os.path.exists(built) and open(built, encoding="utf-8").read().strip() == VERSION,
          open(f"{T}/data/app/build.log", encoding="utf-8").read()[-1500:] if os.path.exists(f"{T}/data/app/build.log") else "no build.log")
    time.sleep(1)
    try:
        answer = json.loads(urllib.request.urlopen(f"http://127.0.0.1:{PORT}/api/version", timeout=10).read())
    except OSError as error:
        answer = {"error": str(error)}
    check("     the web access tells the phones", answer.get("app") is True and answer.get("app_version") == VERSION, json.dumps(answer))
    try:
        served = urllib.request.urlopen(f"http://127.0.0.1:{PORT}/app.apk", timeout=10).read()
    except OSError:
        served = b""
    check("     and serves it (/app.apk)", served != b"" and served == open(f"{T}/data/app/xcluster.apk", "rb").read(), f"{len(served)} bytes")
    status = subprocess.run([BIN, "app"], env=ENV, capture_output=True, text=True, timeout=30)
    check("     xcluster app: built, how to get it", status.returncode == 0 and f"android app {VERSION}" in status.stdout and "app install" in status.stdout, status.stdout)
finally:
    core.terminate()
    try:
        core.wait(15)
    except subprocess.TimeoutExpired:
        core.kill()
shutil.rmtree(OUT, ignore_errors=True)
shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if failed else 0)
