#!/usr/bin/env python3
# The information popups and the tables of the web page, its own code run by node on a small stand-in of a browser: the titles, tables (a header row and its rule,
# or name | value), notes, bullets and keys of an information (/info, /usage, /jobs...); a column of numbers to the right; a | escaped kept in its cell; the markdown
# of a display draws its tables the same way; the bars of /context, /usage coloured. The script of the page still parses.
# Usage: tests/web/page_info.py [ignored]   (needs node; no node: nothing run, ok)
"""The information popups and the tables of the web page."""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
PAGE = open(os.path.join(HERE, "..", "..", "templates", "web.html"), encoding="utf-8").read()
if shutil.which("node") is None:
    print("ok   no node here: not run")
    sys.exit(0)

def part(start: str, end: str) -> str:
    at = PAGE.index(start)
    return PAGE[at:PAGE.index(end, at)]

CODE = part("function numericCell(raw)", "// an information in a popup") + part("function inlineMarkdown(text)", "function svgOf(")
HARNESS = r"""
const vm = require("vm");
let failed = false;
const check = (name, ok, detail) => { failed = failed || !ok; console.log((ok ? "ok   " : "FAIL ") + name + (!ok && detail !== undefined ? "  (" + JSON.stringify(detail) + ")" : "")); };
class Node {
    constructor(tag, cls, text) { this.tag = tag; this.className = cls || ""; this.children = []; this.own = text === undefined ? "" : String(text);
        const self = this; this.classList = {add(c) { self.className = (self.className + " " + c).trim(); }}; }
    get textContent() { return this.own + this.children.map((c) => c.textContent).join(""); }
    set textContent(text) { this.own = String(text); this.children = []; }
    append(...nodes) { for (const n of nodes) this.children.push(n); }
    insertRow() { const tr = new Node("tr"); this.children.push(tr); return tr; }
    get outerHTML() { if (this.tag === "#text") return this.own; return "<" + this.tag + (this.className ? ' class="' + this.className + '"' : "") + ">" + this.own + this.children.map((c) => c.outerHTML).join("") + "</" + this.tag + ">"; }
    all(tag) { return this.children.flatMap((c) => (c.tag === tag ? [c] : []).concat(c.all(tag))); }
}
const sandbox = {console, el: (tag, cls, text) => new Node(tag, cls, text),
    document: {createElement: (tag) => new Node(tag), createTextNode: (text) => new Node("#text", "", text)}};
vm.createContext(sandbox);
vm.runInContext(process.argv[1] + "\nthis.page_ = {numericCell, styledTable, tableCells, infoRich, markdown};", sandbox);
const {numericCell, styledTable, tableCells, infoRich, markdown} = sandbox.page_;

// the cells of numbers, as the terminal and the window read them
for (const cell of ["3.3M", "$5.70", "~0.3%", "12 s", "1,024", "0", "1 024", "-4", "≈ 2k", "5 turns", "200k"])
    check("a number: " + cell, numericCell(cell) === true);
for (const cell of ["claude", "s1", "12 apples", "v2.1.0x", "", "auto", "/tmp/a"])
    check("not a number: " + JSON.stringify(cell), numericCell(cell) === false);

// a table with a header: its row in th, the numbers to the right, the first column bold
const table = styledTable([["scope", "tokens", "cost"], ["this session", "3.3M", "$5.70"], ["today", "?", "$0.10"]], true);
const rows = table.all("tr");
check("a table: framed (its class)", table.className === "styled-table");
check("     its header in th", rows[0].children.every((c) => c.tag === "th"), rows[0].outerHTML);
check("     the numbers to the right, ? left aside", rows[1].children[1].className.includes("num") && rows[2].children[1].className.includes("num") && rows[1].children[2].className.includes("num"), table.outerHTML);
check("     the text to the left, its first column bold", !rows[1].children[0].className.includes("num") && rows[1].children[0].className.includes("lead"), table.outerHTML);

// a | escaped stays in its cell
check("a \\| kept in its cell", JSON.stringify(tableCells("| a \\| b | c |")) === JSON.stringify(["a | b", "c"]), tableCells("| a \\| b | c |"));

// an information: its parts
const info = infoRich("# shown (s1) · idle\n\nthe summary\n| category | none |\n| tokens | 12k |\n\n## Agents\n\n| id | kind | time |\n|---|---|---|\n| t1 | agent | 4 s |\n\n> /kill <id> stops one\n- a bullet\nwhy: a reason\n  lined   up\n\n\n");
const tags = info.children.map((c) => c.tag + (c.className ? "." + c.className : ""));
check("an information: its title", info.children[0].tag === "h3" && info.children[0].textContent === "shown (s1) · idle", tags);
const tables = info.all("table");
check("     a table without a header: name | value, the names muted", tables.length === 2 && tables[0].all("th").length === 0 && tables[0].all("td")[0].className.includes("key"), tables.map((t) => t.outerHTML));
check("     a table with its rule: a header row", tables[1].all("th").length === 3 && tables[1].all("tr").length === 2 && tables[1].all("td")[2].className.includes("num"), tables[1] && tables[1].outerHTML);
check("     a sub title", info.children.some((c) => c.tag === "h4" && c.textContent === "Agents"), tags);
check("     a note", info.children.some((c) => c.className === "note" && c.textContent === "/kill <id> stops one"), tags);
check("     a bullet", info.children.some((c) => c.children.length === 2 && c.children[0].className === "dot"), tags);
check("     a key: value", info.children.some((c) => c.children.length === 2 && c.children[0].className === "key" && c.children[0].textContent === "why: "), tags);
check("     a line lined up kept as it is", info.children.some((c) => c.className === "mono" && c.textContent === "  lined   up"), tags);
check("     the blank lines at its end dropped", info.children[info.children.length - 1].className === "mono", tags);

// the bars of /context, /usage: a gauge coloured by its level, a share in the accent
const bars = infoRich("used: ████░░░░ 90% · 270k / 300k\n| part | share |\n|---|---|\n| Skills | ■□□ 3% |\n| low | ██░░░░░░ 20% |");
const gauge = bars.children[0].children;
check("a gauge: coloured by its level (past 85%: error), the rest apart", gauge.some((c) => c.className === "bar-error" && c.textContent === "████")
    && gauge.some((c) => c.className === "bar-rest" && c.textContent === "░░░░"), bars.children[0].outerHTML);
const cells = bars.all("td");
check("     a share: the accent", cells.length === 4 && cells[1].children.some((c) => c.className === "bar-share"), cells.map((c) => c.outerHTML));
check("     a low one: ok", cells.length === 4 && cells[3].children.some((c) => c.className === "bar-ok"), cells.map((c) => c.outerHTML));

// the markdown of a display: its tables styled too, the text around kept
const html = markdown("before\n| a | b |\n|---|---|\n| x | 2 |\nafter");
check("the markdown of a display: its table styled", html.includes('<table class="styled-table">') && html.includes("<th>a</th>") && html.includes('class="num">2<'), html);
check("     the text around it", html.startsWith("<p>before</p>") && html.endsWith("<p>after</p>"), html);
process.exit(failed ? 1 : 0);
"""
result = subprocess.run(["node", "-e", HARNESS, CODE], capture_output=True, text=True, timeout=120)
print(result.stdout, end="")
if result.returncode != 0 and result.stderr:
    print(result.stderr[-2000:])
failed = result.returncode != 0

# the whole script of the page still parses (a slip there: a blank page)
with tempfile.TemporaryDirectory() as folder:
    scripts = re.findall(r"<script>(.*?)</script>", PAGE, re.S)
    path = os.path.join(folder, "page.js")
    with open(path, "w", encoding="utf-8") as out:
        out.write("\n".join(scripts))
    parsed = subprocess.run(["node", "--check", path], capture_output=True, text=True, timeout=60)
    print(("ok   " if parsed.returncode == 0 else "FAIL ") + "the script of the page parses" + ("" if parsed.returncode == 0 else "  (" + parsed.stderr[-800:] + ")"))
    failed = failed or parsed.returncode != 0
sys.exit(1 if failed else 0)
