#!/usr/bin/env python3
# $category against a running core: the completion proposes categories only (a node above them with what is below it), # the tags only, the
# search finds the sessions of a category and of the ones below (the archived ones too), #category still resolves, a variable stays a text.
# Usage: tests/ui/category_search.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The sessions pointed at by their category."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

TAG = 14        # cluster::CompletionKind
CATEGORY = 15

c = Core("category-search", '[ui]\nnotify = false\nmachine_days = 0\n[sessions]\nauto_label = false\n[commands]\nclaude = "{AGENT}"\n',
         "fake_claude.py")
try:
    c.start("--no-global")
    sids = {}
    for name, category, tag in (("alpha", "bugfix", "core"), ("beta", "docs", "core"), ("gamma", "dev", "extra")):
        sids[name] = c.spawn(name, "hello")
        c.ask({"cmd": "describe", "session": sids[name], "category": category, "tags": [tag]})
    c.ask({"cmd": "taxonomy", "action": "set_parent", "node": "bugfix", "parent": "dev"})

    def completed(kind: int, query: str = "") -> dict:
        data = c.ask({"cmd": "complete", "session": sids["alpha"], "kind": kind, "query": query}).get("data") or []
        return {item["value"]: item["description"] for item in data}

    def found(text: str) -> set:
        data = c.ask({"cmd": "search", "text": text}).get("data") or []
        return {hit["session"] for hit in data if hit["text"].startswith(("[category]", "[label]"))}

    categories = completed(CATEGORY)
    check("$ completes the categories only", set(categories) == {"bugfix", "docs", "dev"}, str(categories))
    check("     a broader node counts what is below it", categories.get("dev") == "2 sessions", str(categories))
    check("     the most used first", next(iter(categories), "") == "dev", str(categories))
    tags = completed(TAG)
    check("# completes the tags only", set(tags) == {"core", "extra"}, str(tags))
    check("search $dev: the category and what is below it", found("$dev") == {sids["alpha"], sids["gamma"]}, str(found("$dev")))
    check("search $docs: its sessions", found("$docs") == {sids["beta"]}, str(found("$docs")))
    check("search of an unknown category: none", found("$nothing") == set(), str(found("$nothing")))
    check("a variable stays a text", found("$HOME") == set(), str(found("$HOME")))
    check("#category still finds its sessions", found("#bugfix") == {sids["alpha"]}, str(found("#bugfix")))
    c.ask({"cmd": "close", "session": sids["beta"]})
    c.wait(lambda: not c.listed(sids["beta"]), 20)
    check("an archived session: still found by its category", found("$docs") == {sids["beta"]}, str(found("$docs")))
    check("     its category no longer completed", "docs" not in completed(CATEGORY), str(completed(CATEGORY)))
finally:
    c.clean()
fake_harness.finish()
