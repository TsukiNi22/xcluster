#!/usr/bin/env python3
# A prompt of the web page (and of the phone app, the same page), its own code run by node on a small stand-in of a browser: sent whole (accents, symbols, emoji, long), back in the field with its
# files when the computer does not confirm it (refused, out, no answer, the page killed meanwhile), never cleared as sent; every character of a prompt drawn, ``` in a line included.
# Usage: tests/web/page_send.py [ignored]   (needs node; no node: nothing run, ok)
"""A prompt of the page is never lost or cut."""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = open(os.path.join(HERE, "..", "..", "templates", "web.html"), encoding="utf-8").read()
if shutil.which("node") is None:
    print("ok   no node here: not run")
    sys.exit(0)


def part(start, end):
    at = PAGE.index(start)
    return PAGE[at:PAGE.index(end, at)]


CODE = "\n".join([part("async function act(request, failed)", "// /autocompact typed alone"),
                  part("// a prompt sent: what the computer", '$("composer").addEventListener("submit"'),
                  part("function renderText(container, text)", "// ---- the rich displays")])
DRAFT = part("// the prompt not sent yet: kept", "function autosize()")
HARNESS = r"""
const vm = require("vm");
let failed = false;
const check = (name, ok, detail) => { failed = failed || !ok; console.log((ok ? "ok   " : "FAIL ") + name + (!ok && detail !== undefined ? "  (" + JSON.stringify(detail).slice(0, 300) + ")" : "")); };
const code = process.argv[1], draft = process.argv[2];
function page(saved, answer) {
    const kept = Object.assign({}, saved);
    const field = {value: "", events: {}, addEventListener(n, f) { this.events[n] = f; }, focus() {}};
    const sent = [], toasts = [], cards = [], drawn = [];
    const sandbox = {console, TextEncoder, JSON, Math, Array, Promise, Object, String, Error, setTimeout, clearTimeout, current: "s1", attached: {}, lastState: {sessions: []}, shownAsk: "", failureLocal: null,
        store: {get: (k, f) => kept[k] || f, set: (k, v) => { kept[k] = v; }}, $: () => field, autosize() {}, drawChips() {}, toast: (t) => toasts.push(t), refresh() {},
        renderFailure: () => cards.push(1), cmd: async (request) => { sent.push(request); return answer(request); }, waitAttachments: async () => true,
        takeAttachments: () => { const f = sandbox.attached.s1 || []; sandbox.attached.s1 = []; return f; }, attachList: () => sandbox.attached.s1 || [],
        stopReading() {}, jumpToEnd() {}, promptMode() {}, helperOpen() {}, pick() {}, applyAsked() {}, infoBox() {}, visionBox() {}, pluginsWindow() {},
        improveStart() {}, contextSizes() {}, shareShell() {}, deleteSession() {}, getComputedStyle: () => ({}),
        window: {addEventListener() {}}, document: {addEventListener() {}, createElement: (tag) => ({tag, textContent: ""}), createTextNode: (t) => ({tag: "#text", textContent: t})}};
    vm.createContext(sandbox);
    vm.runInContext(code + "\nthis.send_ = send; this.render_ = renderText;", sandbox);
    return {sandbox, field, kept, sent, toasts, cards, drawn, start: () => vm.runInContext(draft, sandbox)};
}
const down = (message, name) => () => { const e = new Error(message); if (name) e.name = name; throw e; };
(async () => {
    const texts = ["plain", "é à ç ù € — “q” «g»", "emoji 😀 👨‍👩‍👧 🏴\u{E0067}\u{E0062}\u{E007F} e\u0301", "```not a fence``` kept\nlast line é",
        "x".repeat(4096) + "é€😀", "é€😀".repeat(100000), "two\n\nlines\ttab end"];
    for (const [n, text] of texts.entries()) {
        const p = page({}, () => ({}));
        await p.sandbox.send_(text);
        check("sent whole " + n, p.sent.length === 1 && p.sent[0].text === text, p.sent[0] && p.sent[0].text.length);
        check("     nothing left to confirm", (p.kept["xc-unsent"] || "[]") === "[]" && p.field.value === "", p.kept);
    }
    for (const [name, answer] of [["refused", down("the prompt is too long")], ["out", down("not connected")], ["no network", down("Failed to fetch", "TypeError")],
            ["no answer", down("timed out", "TimeoutError")]]) {
        const p = page({}, answer);
        const file = {state: "ready", path: "/a/b.png", image: true};
        p.sandbox.attached.s1 = [file];
        await p.sandbox.send_("é à 😀 the whole text");
        check(name + ": back in the field, whole", p.field.value === "é à 😀 the whole text", p.field.value);
        check("     kept for a reload, its file back", p.kept["xc-draft"] === "é à 😀 the whole text" && p.sandbox.attached.s1[0] === file, p.kept);
        check("     said, no second way to send it", p.toasts.some((t) => t.startsWith("Not sent")) && p.cards.length === 0 && p.sandbox.failureLocal === null, p.toasts);
    }
    // over the size of a request (600 000 é = 1.2 MB): never sent, never cut
    const long = page({}, () => ({}));
    await long.sandbox.send_("é".repeat(600000));
    check("too long: not sent, whole in the field, said", long.sent.length === 0 && long.field.value === "é".repeat(600000) && long.toasts.some((t) => t.includes("too long")), [long.sent.length, long.toasts]);
    // typed while the send was failing: after the text given back
    let p = page({}, () => { p.field.value = "typed meanwhile"; throw new Error("no"); });
    await p.sandbox.send_("first");
    check("typed meanwhile: kept after it", p.field.value === "first\ntyped meanwhile", p.field.value);
    // the page killed while a prompt was in flight
    p = page({"xc-unsent": JSON.stringify(["in flight é"]), "xc-draft": "being typed"}, () => ({}));
    p.start();
    check("page killed meanwhile: given back, said", p.field.value === "in flight é\nbeing typed" && p.kept["xc-unsent"] === "[]" && p.toasts.length === 1, [p.field.value, p.toasts]);
    // the same message twice: two sends, both confirmed
    p = page({}, () => ({}));
    await Promise.all([p.sandbox.send_("same"), p.sandbox.send_("same")]);
    check("the same message twice: sent twice, none left", p.sent.length === 2 && p.kept["xc-unsent"] === "[]", p.kept);
    // every character of a prompt drawn
    const drawn = (text) => { const out = []; p.sandbox.render_({append: (n) => out.push(n)}, text); return out; };
    for (const text of ["a ``` b é 😀 end", "see ```code``` here", "```\n", "line\n``` not a language é\nrest"]) {
        const got = drawn(text).map((n) => n.textContent).join("");
        const want = text.replace(/^```[\w+#.-]*[ \t]*(\n|$)/gm, "");
        check("drawn whole: " + JSON.stringify(text), got === want, got);
    }
    const fenced = drawn("before\n```cpp\nint é;\n```\nafter");
    check("a block still drawn as code", fenced.length === 3 && fenced[1].tag === "pre" && fenced[1].textContent === "int é;" && fenced[2].textContent === "after", fenced);
    process.exit(failed ? 1 : 0);
})();
"""
run = subprocess.run(["node", "-e", HARNESS, "--", CODE, DRAFT], capture_output=True, text=True, timeout=60)
print(run.stdout + run.stderr[-1500:], end="", flush=True)
sys.exit(run.returncode)
