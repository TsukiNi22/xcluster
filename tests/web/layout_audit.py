#!/usr/bin/env python3
# The web page at every size (phones upright and on their side, a tablet, a laptop, a large screen): Firefox headless (Marionette) on a core of
# its own, the page logged in, each scene drawn (the list, a session open with every display block, the grid, graph, hub and tree views, the
# settings, the alerts, the docs, the questions, their categories and previews, a permission, the upgrade popup), then checked: the page wider
# than the screen, a pane scrolled sideways, things overlapping in the same layer, text spilling out of its box or cut, something off the
# screen, a pane squeezed or collapsed, text too small, buttons too small to touch on a phone. Screenshots kept with --shots <folder>.
# Usage: tests/web/layout_audit.py [path/to/xcluster] [--shots dir] [--scene a,b] [--size WxH,WxH]   (needs firefox; none: skipped, ok)
# (ctest: three sizes, a small phone upright, one on its side, a laptop; every size: run it by hand)
"""The web page at every size: nothing overlapping, nothing off the screen, readable."""
import base64
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from typing import Any, Callable

ARGS = [a for a in sys.argv[1:]]
def option(name: str) -> str:
    if name in ARGS:
        at = ARGS.index(name)
        value = ARGS[at + 1]
        del ARGS[at:at + 2]
        return value
    return ""
SHOTS = option("--shots")
ONLY = option("--scene")
SIZE = option("--size")
HERE = os.path.dirname(os.path.abspath(__file__))
BIN = os.path.abspath(ARGS[0] if ARGS else os.path.join(HERE, "..", "..", "xcluster"))
FIREFOX = shutil.which("firefox")
if FIREFOX is None:
    print("ok   no firefox here: not run")
    sys.exit(0)
T = tempfile.mkdtemp(prefix="xc-layout-")
FAKE = os.path.join(HERE, "..", "harness", "fake_claude.py")
PORT = 29800 + os.getpid() % 1500
MARIONETTE = PORT + 3
REPLY = """## A heading of the answer, long enough to wrap on a phone screen
Some text with `inline code`, a **bold** part and a link https://example.com/a/very/long/path/that/never/breaks/by/itself/at/all/index.html.

| column | another column | a third one with a long title | numbers |
|---|---|---|---:|
| a cell | another cell with more words in it | short | 1 234 567 |
| averyveryverylongwordwithoutanyspaceinsideitatall | b | c | 42 |

```cpp
const std::string really_long_line = "a line of code far longer than any phone screen can hold, it must scroll inside its block";
```

- a list item
- another one, longer, so that it takes two lines on a small screen at least once
  - nested

> a quote, said by someone
"""
ENV = {k: v for k, v in os.environ.items() if not k.startswith("XCLUSTER_")}
ENV.update(XCLUSTER_CONFIG_DIR=f"{T}/cfg", XCLUSTER_DATA_DIR=f"{T}/data", XCLUSTER_SOCKET=f"{T}/sock", XDG_RUNTIME_DIR=f"{T}/run", XDG_CACHE_HOME=f"{T}/cache",
           HOME=f"{T}/home", FAKE_CLAUDE_LOG=f"{T}/fake.log", XCLUSTER_TEST="1", XCLUSTER_NO_SUPERVISOR="1", XCLUSTER_DISCOVERY_PORT=str(PORT + 1),
           FAKE_CLAUDE_REPLY=REPLY)
SIZES = [(320, 568), (360, 740), (390, 844), (740, 360), (768, 1024), (1280, 800), (1920, 1080)]
if SIZE:
    SIZES = [tuple(int(x) for x in one.split("x")) for one in SIZE.split(",")]
failed = False

def check(name: str, ok: bool, detail: str = "") -> None:
    global failed
    failed = failed or not ok
    print(("ok   " if ok else "FAIL ") + name + (f"\n{detail}" if detail and not ok else ""), flush=True)

def ask(request: dict) -> dict:
    s = socket.socket(socket.AF_UNIX)
    s.settimeout(10)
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

def until(test: Callable[[], bool], seconds: float = 10) -> bool:
    end = time.time() + seconds
    while time.time() < end:
        try:
            if test():
                return True
        except (OSError, ValueError, KeyError):
            pass
        time.sleep(0.2)
    return False

class Marionette:
    """The remote protocol of Firefox: [0, id, command, params] framed as <length>:<json>."""

    def __init__(self, port: int):
        self.sock = socket.create_connection(("127.0.0.1", port), timeout=60)
        self.buf = b""
        self.id = 0
        self.read()  # its hello

    def read(self) -> object:
        while b":" not in self.buf:
            self.buf += self.sock.recv(1 << 16)
        size, rest = self.buf.split(b":", 1)
        while len(rest) < int(size):
            rest += self.sock.recv(1 << 20)
        self.buf = rest[int(size):]
        return json.loads(rest[:int(size)])

    def cmd(self, name: str, params: dict | None = None) -> dict:
        self.id += 1
        data = json.dumps([0, self.id, name, params or {}]).encode()
        self.sock.sendall(str(len(data)).encode() + b":" + data)
        while True:
            message = self.read()
            if isinstance(message, list) and message[0] == 1 and message[1] == self.id:
                if message[2]:
                    raise RuntimeError(f"{name}: {message[2]}")
                return message[3] or {}

    def page(self, code: str) -> None:
        # in the realm of the page (its let / const globals: lastState, current), not the sandbox of ExecuteScript
        # (its nonce: the page only runs its own scripts)
        self.js("const s = document.createElement('script'); s.nonce = document.querySelector('script[nonce]').nonce; s.textContent = arguments[0];"
                " document.head.append(s); s.remove();", code)

    def js(self, script: str, *args: object) -> Any:
        return self.cmd("WebDriver:ExecuteScript", {"script": script, "args": list(args)}).get("value")

DETECT = r"""
const vw = document.documentElement.clientWidth, vh = window.innerHeight;
const found = [];
const add = (kind, e, detail) => found.push([kind, path(e), detail]);
function path(e) {
    const parts = [];
    for (let x = e; x && x !== document.body && parts.length < 4; x = x.parentElement) {
        let p = x.tagName.toLowerCase();
        if (x.id) p += "#" + x.id;
        else if (typeof x.className === "string" && x.className.trim()) p += "." + x.className.trim().split(/\s+/).slice(0, 2).join(".");
        parts.unshift(p);
        if (x.id) break;
    }
    return parts.join(">");
}
const style = new Map();
const cs = (e) => { let s = style.get(e); if (!s) { s = getComputedStyle(e); style.set(e, s); } return s; };
function shown(e) {
    // (checkVisibility: the inside of a closed <details> too, laid out but never drawn)
    if (e.checkVisibility && !e.checkVisibility({opacityProperty: true, visibilityProperty: true, contentVisibilityAuto: true})) return false;
    for (let x = e; x; x = x.parentElement) {
        const s = cs(x);
        if (s.display === "none" || s.visibility === "hidden" || parseFloat(s.opacity) < 0.05) return false;
    }
    const r = e.getBoundingClientRect();
    return r.width >= 1 && r.height >= 1;
}
// what can be seen of it: cut by every ancestor that clips, and by the screen
function seen(e) {
    const r = e.getBoundingClientRect();
    let L = r.left, T = r.top, R = r.right, B = r.bottom;
    for (let a = e.parentElement; a; a = a.parentElement) {
        const s = cs(a);
        if (s.overflowX !== "visible" || s.overflowY !== "visible") {
            const q = a.getBoundingClientRect();
            if (s.overflowX !== "visible") { L = Math.max(L, q.left); R = Math.min(R, q.right); }
            if (s.overflowY !== "visible") { T = Math.max(T, q.top); B = Math.min(B, q.bottom); }
        }
        if (s.position === "fixed") break;
    }
    L = Math.max(L, 0); T = Math.max(T, 0); R = Math.min(R, vw); B = Math.min(B, vh);
    return R - L >= 1 && B - T >= 1 ? {L, T, R, B} : null;
}
// its layer: the nearest fixed or sticky box (a popup, a bar, a drawer), else the page
function layer(e) {
    for (let x = e; x; x = x.parentElement) { const p = cs(x).position; if (p === "fixed" || p === "sticky") return x; }
    return document.body;
}
// a sideways scroller between a box and a pane (the box scrolled in it, not the pane)
const scrollsBetween = (e, pane) => { for (let a = e.parentElement; a && a !== pane; a = a.parentElement) { const o = cs(a).overflowX; if (o === "auto" || o === "scroll" || o === "hidden" || o === "clip") return true; } return false; };
const scrollsX = (e) => { for (let a = e.parentElement; a; a = a.parentElement) { const o = cs(a).overflowX; if (o === "auto" || o === "scroll") return true; } return false; };
function textLines(e) {
    const range = document.createRange();
    const out = [];
    for (const n of e.childNodes) {
        if (n.nodeType !== 3 || n.textContent.trim() === "") continue;
        range.selectNodeContents(n);
        out.push(...range.getClientRects());
    }
    return out;
}
function textBox(e) {
    const range = document.createRange();
    let L = Infinity, R = -Infinity;
    for (const n of e.childNodes) {
        if (n.nodeType !== 3 || n.textContent.trim() === "") continue;
        range.selectNodeContents(n);
        for (const q of range.getClientRects()) { L = Math.min(L, q.left); R = Math.max(R, q.right); }
    }
    return R > L ? {L, R} : null;
}
const ownText = (e) => [...e.childNodes].some((n) => n.nodeType === 3 && n.textContent.trim() !== "");
const CONTROL = new Set(["BUTTON", "INPUT", "SELECT", "TEXTAREA", "IMG", "CANVAS", "VIDEO"]);
if (document.documentElement.scrollWidth > vw + 1) add("page-wider", document.documentElement, document.documentElement.scrollWidth + " > " + vw);
// a pane scrolled up and down (the transcript, a list, a popup) never scrolled sideways too: something in it wider than it (named: its widest child)
for (const e of document.body.querySelectorAll("*")) {
    if (e.tagName === "PRE" || e.tagName === "TEXTAREA" || e.closest("svg") || !shown(e)) continue;
    const s = cs(e);
    if (!["auto", "scroll"].includes(s.overflowX) || !["auto", "scroll"].includes(s.overflowY)) continue;
    if (e.scrollHeight <= e.clientHeight + 2 || e.scrollWidth <= e.clientWidth + 2) continue;
    const right = e.getBoundingClientRect().left + e.clientLeft + e.clientWidth;
    let wide = null, most = 0;
    for (const c of e.querySelectorAll("*")) {
        const r = c.getBoundingClientRect();
        if (r.width > 0 && r.right - right > most + 0.5 && !scrollsBetween(c, e)) { most = r.right - right; wide = c; }
    }
    add("pane-wider", e, e.scrollWidth + " > " + e.clientWidth + (wide ? " by " + path(wide) : ""));
}
// a pane scrolled up and down squeezed down to almost nothing (a flex column shrinking it): its content hidden
for (const e of document.body.querySelectorAll("*")) {
    if (e.tagName === "TEXTAREA" || e.tagName === "PRE" || !shown(e) || !["auto", "scroll"].includes(cs(e).overflowY)) continue;
    if (e.clientHeight < 40 && e.scrollHeight > e.clientHeight + 20) add("collapsed", e, e.clientHeight + " px shown of " + e.scrollHeight);
}
// a pane scrolled up and down whose pinned parts (sticky: its buttons) leave its content almost no room
for (const e of document.body.querySelectorAll("*")) {
    if (e.tagName === "TEXTAREA" || !shown(e) || !["auto", "scroll"].includes(cs(e).overflowY) || e.scrollHeight <= e.clientHeight + 2) continue;
    const pinned = [...e.children].filter((c) => cs(c).position === "sticky" && shown(c)).reduce((sum, c) => sum + c.getBoundingClientRect().height, 0);
    if (pinned > 0 && e.clientHeight - pinned < 90) add("squeezed", e, Math.round(e.clientHeight - pinned) + " px left of " + e.clientHeight);
}
const items = [];
for (const e of document.body.querySelectorAll("*")) {
    if (e.closest("svg")) continue;
    const text = ownText(e);
    if (!text && !CONTROL.has(e.tagName)) continue;
    if (!shown(e)) continue;
    const v = seen(e);
    if (!v) continue;
    const s = cs(e);
    const r = e.getBoundingClientRect();
    if (text && parseFloat(s.fontSize) < 11) add("tiny-text", e, s.fontSize);
    // its own text past its box: spilling out (over what is beside), or cut without an ellipsis (a badge or a child placed outside: on purpose)
    const t = text && s.display !== "inline" ? textBox(e) : null;
    if (t && (t.R > r.right + 1 || t.L < r.left - 1)) {
        if (s.overflowX === "visible") add("spills", e, Math.round(t.R - t.L) + " in " + Math.round(r.width));
        else if ((s.overflowX === "hidden" || s.overflowX === "clip") && s.textOverflow !== "ellipsis") add("cut", e, Math.round(t.R - t.L) + " in " + Math.round(r.width));
    }
    if ((r.right > vw + 1 || r.left < -1) && !scrollsX(e) && layer(e) === document.body) add("off-screen", e, Math.round(r.left) + ".." + Math.round(r.right) + " / " + vw);
    if (vw < 600 && (e.tagName === "BUTTON" || (e.tagName === "A" && e.classList.contains("button")) || e.tagName === "SELECT") && (r.height < 24 || r.width < 24))
        add("small-target", e, Math.round(r.width) + "x" + Math.round(r.height));
    // an inline element on several lines: each line its own box (their union covers what is beside them)
    // a text: the boxes of its own lines (what is beside it in its padding covers nothing), a control: its box
    const lines = CONTROL.has(e.tagName) ? [v] : textLines(e);
    const boxes = lines.map((q) => ({L: Math.max(q.left ?? q.L, v.L), T: Math.max(q.top ?? q.T, v.T), R: Math.min(q.right ?? q.R, v.R), B: Math.min(q.bottom ?? q.B, v.B)}))
        .filter((q) => q.R - q.L >= 1 && q.B - q.T >= 1);
    items.push({e, boxes, layer: layer(e)});
}
// two things over each other in the same layer (a popup over the page: on purpose)
for (let i = 0; i < items.length; i++) {
    for (let j = i + 1; j < items.length; j++) {
        const a = items[i], b = items[j];
        if (a.layer !== b.layer || a.e.contains(b.e) || b.e.contains(a.e)) continue;
        let worst = null;
        for (const p of a.boxes) for (const q of b.boxes) {
            const w = Math.min(p.R, q.R) - Math.max(p.L, q.L), h = Math.min(p.B, q.B) - Math.max(p.T, q.T);
            if (w >= 3 && h >= 3 && (!worst || w * h > worst[0] * worst[1])) worst = [w, h];
        }
        if (worst) found.push(["overlap", path(a.e) + "  ×  " + path(b.e), Math.round(worst[0]) + "x" + Math.round(worst[1])]);
    }
}
return {found, vw, vh, count: items.length};
"""

# --- the core, its sessions, the page logged in, firefox
for folder in ("cfg", "data", "run", "cache", "home", "work", "ff"):
    os.makedirs(f"{T}/{folder}")
with open(f"{T}/cfg/config.toml", "w", encoding="utf-8") as config:
    config.write('[global]\nenabled = true\n[ui]\nnotify = false\nmachine_days = 0\n[user]\nname = "t"\nemail = "t@t.t"\n[usage]\naccount = false\n'
                 f'[commands]\nclaude = "{FAKE}"\n[web]\nenabled = true\nport = {PORT}\ntty_port = 0\nhttps = false\napprove = false\n')
with open(f"{T}/ff/user.js", "w", encoding="utf-8") as prefs:
    prefs.write(f'user_pref("marionette.port", {MARIONETTE});\nuser_pref("browser.shell.checkDefaultBrowser", false);\n'
                'user_pref("datareporting.policy.dataSubmissionEnabled", false);\nuser_pref("toolkit.telemetry.reportingpolicy.firstRun", false);\n'
                'user_pref("browser.startup.homepage_override.mstone", "ignore");\nuser_pref("app.update.disabledForTesting", true);\n')
core = subprocess.Popen([BIN, "serve"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, cwd=f"{T}/work")
fox = None
issues: dict[tuple[str, str], list[str]] = {}
try:
    check("the core up", until(lambda: ask({"cmd": "status", "session": "g"}).get("data", {}).get("state") == "idle", 25))
    sessions = []
    for name in ("backend", "a session with a long name that goes on and on", "docs"):
        sid = ask({"cmd": "spawn", "cwd": f"{T}/work", "name": name})["data"]["id"]
        sessions.append(sid)
        until(lambda: ask({"cmd": "status", "session": sid}).get("data", {}).get("state") == "idle", 10)
        ask({"cmd": "send", "session": sid, "text": "show me everything you can draw, with a long prompt so that it wraps on every screen size there is"})
    until(lambda: all(ask({"cmd": "status", "session": s}).get("data", {}).get("state") == "idle" for s in sessions), 15)
    def web_pin() -> str:
        said = subprocess.run([BIN, "web", "pin", "--json"], env=ENV, capture_output=True, text=True, timeout=10).stdout
        return str(json.loads(said or "{}").get("pin", "")).replace(" ", "")
    check("the web access open", until(lambda: web_pin() != "", 20))
    pin = web_pin()
    fox = subprocess.Popen([FIREFOX, "--headless", "--marionette", "--profile", f"{T}/ff", "-no-remote", "about:blank"], env=dict(ENV, MOZ_HEADLESS="1", MOZ_REMOTE_ALLOW_SYSTEM_ACCESS="1"),
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    check("firefox up", until(lambda: socket.create_connection(("127.0.0.1", MARIONETTE), timeout=1).close() is None, 30))
    ff = Marionette(MARIONETTE)
    ff.cmd("WebDriver:NewSession", {"capabilities": {"alwaysMatch": {"acceptInsecureCerts": True}}})
    base = f"http://127.0.0.1:{PORT}"
    ff.cmd("WebDriver:Navigate", {"url": base + "/"})
    logged = ff.js("return fetch('/api/login', {method: 'POST', headers: {'Content-Type': 'application/json'}, body: JSON.stringify({pin: arguments[0], name: 'audit'})})"
                   ".then((r) => r.status)", pin)
    check("logged in", logged == 200, str(logged))
    ff.cmd("WebDriver:Navigate", {"url": base + "/"})
    time.sleep(2)
    first = sessions[1]

    PHONE_AGENT = "Mozilla/5.0 (Linux; Android 15; Pixel 9) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Mobile Safari/537.36"

    def device(phone: bool) -> None:
        # a phone: a touch screen (pointer: coarse, no hover) and its browser; else a mouse - the page loaded again (what it read at its start)
        ff.cmd("Marionette:SetContext", {"value": "chrome"})
        ff.js("Services.prefs.setIntPref('ui.primaryPointerCapabilities', arguments[0]); Services.prefs.setIntPref('ui.allPointerCapabilities', arguments[0]);"
              "if (arguments[1]) Services.prefs.setCharPref('general.useragent.override', arguments[1]); else Services.prefs.clearUserPref('general.useragent.override');",
              1 if phone else 6, PHONE_AGENT if phone else "")
        ff.cmd("Marionette:SetContext", {"value": "content"})
        ff.page("try { localStorage.setItem('xc-app-offer', 'no'); } catch (e) {}")
        ff.cmd("WebDriver:Navigate", {"url": base + "/"})
        time.sleep(2.5)

    def size(w: int, h: int) -> None:
        # the page at w x h CSS pixels: firefox keeps its window 500 px wide at least - a phone is drawn at a density of its own (2 px a pixel,
        # as it is; the window and its size then counted in those pixels)
        ratio = 1.0 if w >= 600 else 2.0
        ff.cmd("Marionette:SetContext", {"value": "chrome"})
        ff.js("Services.prefs.setCharPref('layout.css.devPixelsPerPx', arguments[0]); for (const w of Services.wm.getEnumerator(null)) {"
              " w.document.documentElement.style.setProperty('min-width', '0px', 'important'); }", str(ratio))
        ff.cmd("Marionette:SetContext", {"value": "content"})
        for _ in range(3):
            seen = ff.js("return [document.documentElement.clientWidth, window.innerHeight];")
            rect = ff.cmd("WebDriver:GetWindowRect")
            if seen == [w, h]:
                break
            ff.cmd("WebDriver:SetWindowRect", {"width": max(1, round(rect["width"] + w - seen[0])), "height": max(1, round(rect["height"] + h - seen[1]))})
            time.sleep(0.5)
        time.sleep(0.4)

    def scene_setup(name: str) -> None:
        # each scene from the list (its view, its panel, its popup)
        ff.page("try { closePanels(); } catch (e) {} try { setView('chat'); } catch (e) {}")
        if name == "list":
            ff.page("current = ''; render(lastState);")
        elif name == "session":
            ff.page(f"openSession({json.dumps(first)});")
        elif name in ("grid", "graph", "hub", "tree"):
            ff.page(f"setView({json.dumps(name)});")
        elif name == "settings":
            ff.page("openDrawer();")
        elif name == "alerts":
            ff.page("openAlerts();")
        elif name == "docs":
            ff.page("openDocs('');")
        elif name in ("questions", "categories", "previews", "permission", "upgrade"):
            ask({"cmd": "showcase", "what": name, "platform": "web"})
            time.sleep(1)
            asking = [one.get("id") for one in ask({"cmd": "list"}).get("data", []) if one.get("name") == "showcase"]
            if asking:  # its session open: its popup shown
                ff.page(f"openSession({json.dumps(asking[0])});")
        elif name == "displays":
            ask({"cmd": "showcase", "what": "displays", "platform": "web"})
            time.sleep(6)
            asking = [one.get("id") for one in ask({"cmd": "list"}).get("data", []) if one.get("name") == "showcase"]
            if asking:  # its session open: every display block
                ff.page(f"openSession({json.dumps(asking[0])});")
        time.sleep(1.5)

    def scene_end(name: str) -> None:
        # its popups closed: the questions declined, the permissions denied
        for _ in range(6):
            try:
                if not ask({"cmd": "ask"}).get("data"):
                    break
                ask({"cmd": "ask", "action": "decline"})
            except (OSError, ValueError):
                break
        try:
            for one in ask({"cmd": "list"}).get("data", []):
                if one.get("permissions"):
                    ask({"cmd": "deny", "session": one.get("id")})
        except (OSError, ValueError, AttributeError):
            pass
        if name == "upgrade":
            ff.page("document.querySelectorAll('.app-update button, .upgrade button').forEach((b) => { if (/later|close|not now|ok/i.test(b.textContent)) b.click(); });")
        time.sleep(0.5)

    def shoot(scene: str, w: int, h: int) -> None:
        # one size: checked, its screenshot kept (--shots)
        size(w, h)
        result = ff.js(DETECT)
        for kind, where, detail in result["found"]:
            issues.setdefault((kind, scene + " · " + where), []).append(f"{w}x{h}: {detail}")
        if SHOTS:
            os.makedirs(SHOTS, exist_ok=True)
            png = ff.cmd("WebDriver:TakeScreenshot", {"full": False}).get("value", "")
            with open(f"{SHOTS}/{scene}-{w}x{h}.png", "wb") as shot:
                shot.write(base64.b64decode(png))
        print(f"     {w}x{h} (seen {result['vw']}x{result['vh']}): {len(result['found'])} found, {result['count']} checked", flush=True)

    SCENES = ["list", "session", "displays", "grid", "graph", "hub", "tree", "settings", "alerts", "docs", "questions", "categories", "previews", "permission", "upgrade"]
    for phone in (True, False):
        group = [(w, h) for (w, h) in SIZES if (min(w, h) < 600) == phone]
        if not group:
            continue
        device(phone)
        for scene in SCENES:
            if ONLY and scene not in ONLY.split(","):
                continue
            print(f"--- {scene} ({'phone' if phone else 'mouse'})", flush=True)
            scene_setup(scene)
            for (w, h) in group:
                shoot(scene, w, h)
            scene_end(scene)
    lines = []

    for (kind, where), at in sorted(issues.items()):
        lines.append(f"  {kind:13} {where}\n                {'; '.join(at[:4])}{' …' if len(at) > 4 else ''}")
    check("nothing overlapping, off the screen, spilling, cut or too small", not issues, "\n".join(lines))
finally:
    if fox is not None:
        fox.terminate()
        try:
            fox.wait(10)
        except subprocess.TimeoutExpired:
            fox.kill()
    core.terminate()
    try:
        core.wait(15)
    except subprocess.TimeoutExpired:
        core.kill()
    shutil.rmtree(T, ignore_errors=True)
sys.exit(1 if failed else 0)
