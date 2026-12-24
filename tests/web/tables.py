#!/usr/bin/env python3
# The markdown tables of the page: its tableAt / tableCells (templates/web.html) given the cases the C++ parser is checked with
# (tests/ui/table_cases.json), run by node: the same cells on every front-end.
# Usage: tests/web/tables.py
"""The page's table parser against the shared cases."""
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if shutil.which("node") is None:
    print("ok   no node here: the web page not run")
    sys.exit(0)
with open(os.path.join(HERE, "..", "..", "templates", "web.html"), encoding="utf-8") as f:
    page = f.read()
with open(os.path.join(HERE, "..", "ui", "table_cases.json"), encoding="utf-8") as f:
    cases = f.read()
at = page.index("function tableCells(line)")
code = page[at:page.index("// an information of a popup", at)]
HARNESS = r"""
let failed = false;
for (const one of CASES) {
    const t = tableAt(one.lines, one.at);
    const got = t && Object.assign({grid: t.grid, header: t.header, align: t.align, end: t.end}, t.foot === undefined ? {} : {foot: t.foot});
    const want = one.want;
    const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
    const ok = !got || !want ? got === want : ["grid", "header", "align", "end", "foot"].every((k) => same(got[k], want[k]));
    failed = failed || !ok;
    console.log((ok ? "ok   " : "FAIL ") + "web: " + one.name + (ok ? "" : "  (" + JSON.stringify(got) + ")"));
}
process.exit(failed ? 1 : 0);
"""
done = subprocess.run(["node", "-e", code + f"const CASES = {cases};\n" + HARNESS], check=False, timeout=30)
sys.exit(done.returncode)
