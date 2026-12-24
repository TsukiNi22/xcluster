#!/usr/bin/env python3
# The question popup of the web page with questions sorted in categories, its own code run by node on a small stand-in of a browser: the menu (each
# category answered / partial / empty, a click goes into it, Next, Submit with what is left), the confirmation of a Submit with questions left, a
# question page (its category, the Menu button, Done on the last one), the review of a category (Done) and of all of them (by category, Submit);
# questions without categories drawn as before.
# Usage: tests/web/page_categories.py [ignored]   (needs node; no node: nothing run, ok)
"""The question popup of the web page, questions in categories."""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = open(os.path.join(HERE, "..", "..", "templates", "web.html"), encoding="utf-8").read()
if shutil.which("node") is None:
    print("ok   no node here: not run")
    sys.exit(0)

def part(start: str, end: str) -> str:
    at = PAGE.index(start)
    return PAGE[at:PAGE.index(end, at) + len(end)]

CODE = part("const askTyped = {};", "\nfunction askChat(a) {").removesuffix("\nfunction askChat(a) {") + "\n" \
    + part("function askChat(a) {", "\n// the preview of an option").removesuffix("\n// the preview of an option")
HARNESS = r"""
const vm = require("vm");
let failed = false;
const check = (name, ok, detail) => { failed = failed || !ok; console.log((ok ? "ok   " : "FAIL ") + name + (!ok && detail !== undefined ? "  (" + JSON.stringify(detail) + ")" : "")); };
class Node {
    constructor(tag, cls, text) { this.tag = tag; this.className = cls || ""; this.children = []; this.events = {}; this.own = text === undefined ? "" : String(text); this.value = "";
        this.dataset = {}; this.style = {}; this.classList = {add() {}, remove() {}, toggle() {}, contains() { return false; }}; }
    get textContent() { return this.own + this.children.map((c) => c.textContent).join(" "); }
    set textContent(text) { this.own = text; this.children = []; }
    get firstChild() { return this.children[0] || null; }
    append(...nodes) { for (const n of nodes) this.children.push(typeof n === "string" ? new Node("#text", "", n) : n); }
    addEventListener(name, f) { this.events[name] = f; }
    click() { if (this.events.click) return this.events.click({preventDefault() {}}); }
    all(test) { const out = []; for (const c of this.children) { if (test(c)) out.push(c); out.push(...c.all(test)); } return out; }
    button(text) { return this.all((c) => c.tag === "button" && c.textContent.trim().startsWith(text))[0] || null; }
}
const box = new Node("div");
const sent = [];
const sandbox = {console, JSON, Math, Array, Promise, Error, String, Object, Number, Date, setInterval() {}, setTimeout, clearTimeout,
    $: (id) => id === "ask" ? box : null, el: (tag, cls, text) => new Node(tag, cls, text),
    document: {createElement: (tag) => new Node(tag), createTextNode: (text) => new Node("#text", "", text), activeElement: null, querySelectorAll: () => [], addEventListener() {}},
    act: (request) => { sent.push(request); return Promise.resolve({}); }, cmd: (request) => { sent.push(request); return Promise.resolve({}); },
    toast() {}, openSession() {}, renderPreview() {}, prompt: () => null, current: "s1", took: (ms) => Math.floor(ms / 1000) + "s",
    askMarkdown: (text) => new Node("span", "", text),   // the Markdown of a question: its text here (drawn by the page)
    completion: {input: null}, closeComplete() {},   // the completion list of a field (none open here)
    fieldEditor: (kind, session, placeholder) => { const n = new Node("textarea"); n.placeholder = placeholder; n.dataset.askField = kind; n.box = n; return n; },
    fieldPaint() {}};   // the prompt editor of a field: a plain field here
vm.createContext(sandbox);
vm.runInContext(process.argv[1] + "\nthis.api_ = {renderQuestion};", sandbox);
const page = sandbox.api_;
const q = (question, category, about) => {
    const out = {question, header: "H", options: [{label: "a"}, {label: "b"}]};
    if (category) out.category = category;
    if (about) out.category_about = about;
    return out;
};
const questions = [q("Language?", "Architecture", "how it is built"), q("Build?", "Architecture"), q("Theme?", "Interface", "what is seen"), q("Font?", "Interface"),
    q("Anything to add?", "Other")];
const base = {name: "s1", session: "s1", request_id: "core-ask-1", questions, index: 0, cursor: 0, answers: {}, picked: [], notes: [], chat: [], adapted: [], supports: ["chat", "tell", "global", "session", "notes"]};
const draw = (state) => { page.renderQuestion({...base, ...state}); return box.textContent; };
const last = () => sent[sent.length - 1];
// the menu: each category, its mark and count; Next; Submit with what is left
let text = draw({menu: true, cursor: 1, answers: {"Language?": "a", "Build?": "b", "Theme?": "a"}});
check("the menu: its categories and what is answered", text.includes("3 categories · 3/5 answered") && text.includes("1. Architecture") && text.includes("2/2 answered")
    && text.includes("1/2 partial") && text.includes("0/1 empty"), text);
check("     their marks", text.includes("✓") && text.includes("◐") && text.includes("○"), text);
check("     the description of a category", text.includes("how it is built") && text.includes("what is seen"), text);
check("     the one under the cursor", box.all((c) => c.className.includes("ask-category here")).length === 1 && box.all((c) => c.className.includes("ask-category here"))[0].textContent.includes("Interface"));
box.all((c) => c.className.startsWith("ask-category"))[2].click();
check("     a click goes into it", JSON.stringify(last()) === JSON.stringify({cmd: "ask", action: "category", option: 2}), last());
box.button("Next").click();
check("     Next: the next one not finished", JSON.stringify(last()) === JSON.stringify({cmd: "ask", action: "category", option: -1}), last());
check("     Submit tells what is left", box.button("Submit") !== null && box.button("Submit").textContent.includes("(2 left)"), box.button("Submit") && box.button("Submit").textContent);
box.button("Submit").click();
check("     Submit asks first", JSON.stringify(last()) === JSON.stringify({cmd: "ask", action: "submit"}), last());
check("     the chat in the menu", box.all((c) => c.className === "ask-chat").length === 1);
// the confirmation: what is left, Submit now, Cancel
text = draw({menu: true, confirm: true, cursor: 0, answers: {"Language?": "a", "Build?": "b", "Theme?": "a"}});
const confirm = box.all((c) => c.className === "ask-confirm")[0];
check("the confirmation: the categories left", confirm && confirm.textContent.includes("Submit with questions left?") && confirm.textContent.includes("Interface: 1/2 answered")
    && confirm.textContent.includes("Other: empty") && !confirm.textContent.includes("Architecture"), confirm && confirm.textContent);
check("     told as not answered", confirm.textContent.includes("told to s1 as not answered"), confirm.textContent);
confirm.button("Submit").click();
check("     Submit sends now", JSON.stringify(last()) === JSON.stringify({cmd: "ask", action: "submit", now: true}), last());
confirm.button("Cancel").click();
check("     Cancel: back", JSON.stringify(last()) === JSON.stringify({cmd: "ask", action: "back"}), last());
text = draw({menu: true, cursor: 3, answers: Object.fromEntries(questions.map((x) => [x.question, "a"]))});
check("all answered: Review all, Submit without a count", box.button("Review all") !== null && box.button("Submit").textContent === "Submit", text);
// a question page: its category, its place in it, the menu
text = draw({index: 2});
check("a question: its category and its place in it", text.includes("s1 asks · Interface (1/2)") && text.includes("Theme?"), text);
check("     no Back on the first of its category", box.button("Back") === null);
box.button("Menu").click();
check("     Menu: the menu", JSON.stringify(last()) === JSON.stringify({cmd: "ask", action: "menu"}), last());
text = draw({index: 3});
check("     the last of its category: Review", box.button("Review") !== null && box.button("Back") !== null, text);
text = draw({index: 4});
check("     a category of one question: Done", box.button("Done") !== null && text.includes("· Other") && !text.includes("(1/1)"), text);
// the review of a category: its answers only, Done; of all: by category, Submit
text = draw({review: true, index: 1, answers: {"Language?": "a", "Build?": "b"}});
check("the review of a category: its answers only", text.includes("review · Architecture") && text.includes("Language?") && !text.includes("Theme?"), text);
check("     Done, Menu", box.button("Done") !== null && box.button("Menu") !== null && box.button("Cancel") === null, text);
box.button("Done").click();
check("     Done: next (back to the menu)", JSON.stringify(last()) === JSON.stringify({cmd: "ask", action: "next"}), last());
text = draw({review: true, whole: true, index: 4, answers: {"Language?": "a", "Theme?": "b"}});
check("the review of all: by category", text.includes("review your answers, by category") && text.includes("Architecture  1/2 answered") && text.includes("Interface  1/2 answered")
    && text.includes("Other  0/1 answered") && text.includes("(no answer)"), text);
check("     Submit", box.button("Submit") !== null, text);
// the session at the questions: the global answering them, the one asking rewriting them - its turn live, the Global button gone
const work = {who: "the global session", global: true, given_ms: 12000, working: true, verb: "Thinking", step_ms: 4000, turn_ms: 9000, tokens: "1.2k tokens",
    tools: [{name: "mcp__xcluster__session_allow", summary: "s1", ms: 2000}], queued: false};
text = draw({index: 0, global: true, work});
const block = box.all((c) => c.className === "ask-work")[0];
check("given to the global: its turn live", block && block.textContent.includes("the global session answers them (given 12s ago)") && block.textContent.includes("✻ Thinking… 4s")
    && block.textContent.includes("(turn 9s · ↓ 1.2k tokens)") && block.textContent.includes("⎿ session_allow s1  2s"), block && block.textContent);
check("     no Global answers button", box.button("Global answers") === null, text);
text = draw({index: 0, global: true, work: {...work, working: false, queued: true}});
check("     queued behind its turn", text.includes("queued: it ends what it does first"), text);
text = draw({index: 0, telling: true, work: {who: "s1", global: false, working: true, verb: "Writing", step_ms: 1000, turn_ms: 3000, tokens: "", tools: []}});
check("told to the session: its rewrite live", text.includes("s1 reads what you told it and rewrites the questions") && text.includes("✻ Writing… 1s  (turn 3s)"), text);
text = draw({index: 0});
check("     nobody at it: nothing", box.all((c) => c.className === "ask-work")[0].textContent === "" && box.button("Global answers") !== null, text);
// without categories: as before
const plain = questions.map(({category, category_about, ...rest}) => rest);
text = draw({questions: plain, index: 2});
check("without categories: as before", text.includes("s1 asks (3/5)") && box.button("Menu") === null && box.button("Back") !== null, text);
text = draw({questions: plain, review: true, index: 4, answers: {}});
check("     its review: Submit, Cancel", box.button("Submit") !== null && box.button("Cancel") !== null && !text.includes("by category"), text);
process.exit(failed ? 1 : 0);
"""
result = subprocess.run(["node", "-e", HARNESS, CODE], capture_output=True, text=True, timeout=60)
print(result.stdout, end="")
if result.returncode != 0:
    print(result.stderr[-2000:])
sys.exit(result.returncode)
