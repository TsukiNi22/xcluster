#!/usr/bin/env python3
# =============================================================================
# _data.py - data shared by the pages: the versions (CHANGELOG.md and the tags of the repository) and the downloads
# =============================================================================

import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]  # the root of the repository (docs/site/gen -> ../../..)
PROMPT_FILES = ("global.md", "sessions.md", "rendering.md")
VERSION = re.compile(r"^## \[?v?(\d+\.\d+\.\d+|pre-release)\]?(?:\s+-\s+(\d{4}-\d{2}-\d{2}))?")
KIND = re.compile(r"^### (.+)$")
PAGES = "https://tsukini22.github.io/xcluster/"
RAW = "https://raw.githubusercontent.com/TsukiNi22/xcluster/main/"

def human_size(size: int) -> str:
    if size >= 1 << 20:
        return "%.1f MB" % (size / (1 << 20))
    return "%d KB" % max(1, round(size / 1024))

def commit_date(ctx: object) -> str:
    return ctx.git("log", "-1", "--format=%cs") or "-"

def tags(ctx: object) -> dict[str, str]:
    """X.Y.Z -> the short hash of the commit of its tag vX.Y.Z."""
    out = ctx.git("for-each-ref", "refs/tags", "--format=%(refname:short) %(if)%(*objectname)%(then)%(*objectname:short)%(else)%(objectname:short)%(end)")
    found: dict[str, str] = {}
    for line in out.splitlines():
        name, _, commit = line.partition(" ")
        if name.startswith("v"):
            found[name[1:]] = commit
    return found

def changes(ctx: object) -> list[dict]:
    """One entry per version of CHANGELOG.md, newest first: version ("next": not released yet), date, commit of its tag, entries (kind, text)."""
    commits = tags(ctx)
    versions: list[dict] = []
    kind = ""
    for line in (ROOT / "CHANGELOG.md").read_text(encoding="utf-8").splitlines():
        if m := VERSION.match(line):
            name = "next" if m.group(1) == "pre-release" else m.group(1)
            versions.append({"version": name, "date": m.group(2) or "", "commit": commits.get(name, ""), "entries": []})
            kind = ""
        elif not versions:
            continue
        elif k := KIND.match(line):
            kind = k.group(1).strip()
        elif line.startswith("- "):
            versions[-1]["entries"].append({"kind": kind, "text": line[2:].strip()})
        elif line.startswith("  ") and line.strip() and versions[-1]["entries"]:
            versions[-1]["entries"][-1]["text"] += " " + line.strip()
    return [v for v in versions if v["entries"]]

def downloads(ctx: object, lang: str) -> list[dict]:
    en = lang == "en"
    rows: list[dict] = []
    setup = ROOT / "setup.sh"
    rows.append({"name": "setup.sh", "href": RAW + "setup.sh", "version": "main", "size": human_size(setup.stat().st_size) if setup.exists() else "-"})
    rows.append({"name": "xcluster, xcluster-db, xcluster-as" if en else "xcluster, xcluster-db, xcluster-as", "href": "downloads.html#packages", "version": ctx.version,
                 "size": "RPM, DEB, Arch"})
    rows.append({"name": "xcluster.apk", "href": "downloads.html#apk", "version": ctx.version, "size": "built on your computer" if en else "compilé sur votre ordinateur"})
    pdf = ROOT / "docs" / "site" / "downloads" / "xcluster-audit-report.pdf"
    if pdf.exists():
        rows.append({"name": "audit-report.pdf", "href": "xcluster-audit-report.pdf", "version": ctx.version, "size": human_size(pdf.stat().st_size)})
    for name in PROMPT_FILES:
        source = ROOT / "templates" / name
        if source.exists():
            rows.append({"name": name, "href": name, "version": "%s (%s)" % (ctx.version, ctx.commit), "size": human_size(source.stat().st_size)})
    return rows
