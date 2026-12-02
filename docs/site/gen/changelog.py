#!/usr/bin/env python3
# =============================================================================
# changelog.py - the changelog (per version, from CHANGELOG.md), the versions page (build info, requirements,
#                version -> commit of its tag) and the downloads page
# =============================================================================

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
import _data  # noqa: E402

def series(version: str) -> str:
    parts = version.split(".")
    return ".".join(parts[:2]) if len(parts) >= 2 and version != "next" else "next"

def ident(version: str) -> str:
    return "v" + re.sub(r"[^0-9a-z]+", "-", version)

KINDS_FR = {"Added": "Ajouté", "Changed": "Modifié", "Fixed": "Corrigé", "Removed": "Retiré", "Deprecated": "Déprécié", "Security": "Sécurité",
            "In Progress": "En cours"}

def changelog_md(ctx: object, lang: str) -> str:
    en = lang == "en"
    versions = _data.changes(ctx)
    out = ["Every version of xcluster with its changes, newest first, from the `CHANGELOG.md` of the repository (in English). Each version names the commit of its tag.\n" if en else
           "Chaque version de xcluster avec ses changements, de la plus récente à la plus ancienne, depuis le `CHANGELOG.md` du dépôt (en anglais). Chaque version donne le commit de son tag.\n"]
    groups: dict[str, list[dict]] = {}
    for v in versions:
        groups.setdefault(series(v["version"]), []).append(v)
    for ser, items in groups.items():
        title = ("Not released yet" if en else "Pas encore publié") if ser == "next" else (("Series %s" if en else "Série %s") % ser)
        out.append("## %s {#s-%s}\n" % (title, ser.replace(".", "-")))
        for v in items:
            label = v["version"] if v["version"] != "next" else ("Next" if en else "Prochaine")
            out.append("### %s {#%s}\n" % (label, ident(v["version"])))
            meta = " · ".join(x for x in ("*%s*" % v["date"] if v["date"] else "", "`%s`" % v["commit"] if v["commit"] else "") if x)
            if meta:
                out.append(meta + "\n")
            kind = None
            for e in v["entries"]:
                if e["kind"] != kind:
                    kind = e["kind"]
                    if kind:
                        out.append("\n**%s**\n" % (kind if en else KINDS_FR.get(kind, kind)))
                out.append("- %s" % e["text"])
            out.append("")
    return "\n".join(out)

def versions_md(ctx: object, lang: str) -> str:
    en = lang == "en"
    versions = [v for v in _data.changes(ctx) if v["version"] != "next"]
    deps = [("libutils", "5.0.0"), ("nlohmann/json", "3.10"), ("toml++", "3.0"), ("FTXUI", "6.1.9"), ("Qt6 Widgets", "6.2 (%s)" % ("optional" if en else "optionnel")),
            ("OpenSSL", "%s" % ("optional" if en else "optionnel")), ("CMake", "3.20"), ("C++", "20")]
    out = ["## %s {#build}\n" % ("This documentation" if en else "Cette documentation")]
    out.append("| | |\n|---|---|")
    out.append("| xcluster | `%s` |" % ctx.version)
    out.append("| commit | `%s` |" % ctx.commit)
    out.append("| %s | %s |" % ("commit date" if en else "date du commit", _data.commit_date(ctx)))
    out.append("")
    out.append("%s\n" % ("The version and commit shown at the bottom of every page are those of the build that generated it; `xcluster --version` gives the one of your binary." if en else
                         "La version et le commit affichés en bas de chaque page sont ceux du build qui l'a générée ; `xcluster --version` donne celle de votre binaire."))
    out.append("## %s {#requirements}\n" % ("Requirements" if en else "Prérequis"))
    out.append("| %s | %s |\n|---|---|" % ("Component" if en else "Composant", "Version"))
    for name, ver in deps:
        out.append("| %s | %s |" % (name, ver))
    out.append("")
    out.append("## %s {#history}\n" % ("Version to commit" if en else "Version et commit"))
    out.append("| Version | Date | Commit |\n|---|---|---|")
    for v in versions:
        out.append("| [%s](page:changelog#%s) | %s | %s |" % (v["version"], ident(v["version"]), v["date"] or "-", "`%s`" % v["commit"] if v["commit"] else "-"))
    return "\n".join(out)

def downloads_md(ctx: object, lang: str) -> str:
    en = lang == "en"
    rows = _data.downloads(ctx, lang)
    out = []
    out.append(("What can be downloaded, with the version and the size read from the build. xcluster is installed from its packages (RPM, DEB, Arch) or built from "
                "the sources; the phone app is built on your own computer.\n") if en else
               ("Ce qui peut être téléchargé, avec la version et la taille lues dans le build. xcluster s'installe depuis ses paquets (RPM, DEB, Arch) ou se compile "
                "depuis les sources ; l'application téléphone est compilée sur votre propre ordinateur.\n"))
    out.append("| %s | %s | %s |\n|---|---|---|" % ("File" if en else "Fichier", "Version", "Size" if en else "Taille"))
    for r in rows:
        out.append("| [%s](%s) | %s | %s |" % (r["name"], r["href"], r["version"], r["size"]))
    out.append("")
    out.append("## %s {#packages}\n" % ("Packages" if en else "Paquets"))
    out.append(("The signed repository of the packages is on [GitHub Pages](%s): `xcluster` (optimized), `xcluster-db` (debug), `xcluster-as` (AddressSanitizer), "
                "each with a `-pre` channel. `setup.sh` registers it in dnf, apt or pacman (see [Install](page:install#distros)).\n") % _data.PAGES if en else
               ("Le dépôt signé des paquets est sur [GitHub Pages](%s) : `xcluster` (optimisé), `xcluster-db` (debug), `xcluster-as` (AddressSanitizer), "
                "chacun avec un canal `-pre`. `setup.sh` l'enregistre dans dnf, apt ou pacman (voir [Installation](page:install#distros)).\n") % _data.PAGES)
    out.append("## %s {#script}\n" % ("Install script" if en else "Script d'installation"))
    out.append(("`setup.sh` registers the repository and its key; `--install` also installs xcluster:\n") if en else
               ("`setup.sh` enregistre le dépôt et sa clé ; `--install` installe aussi xcluster :\n"))
    out.append("```bash\ncurl -fsSL %ssetup.sh | bash -s -- --install\n```\n" % _data.RAW)
    out.append("## %s {#prompts}\n" % ("System prompts" if en else "Prompts système"))
    out.append(("The default prompts, taken from `templates/` of the build named in the Version column: [global.md](global.md), [sessions.md](sessions.md), "
                "[rendering.md](rendering.md). See [System prompts](page:system-prompts).\n") if en else
               ("Les prompts par défaut, pris dans `templates/` du build nommé dans la colonne Version : [global.md](global.md), [sessions.md](sessions.md), "
                "[rendering.md](rendering.md). Voir [Prompts système](page:system-prompts).\n"))
    out.append("## %s {#apk}\n" % ("Android app" if en else "Application Android"))
    out.append(("The APK is **built on your computer** by `xcluster app build` (the Android SDK and a JDK), signed with your own key, and served by xcluster itself "
                "at `/app.apk` once the web access is open. It is never downloaded from a third party: see [Notifications and the phone app](page:notifications-apk).\n") if en else
               ("L'APK est **compilé sur votre ordinateur** par `xcluster app build` (le SDK Android et un JDK), signé avec votre propre clé, et servi par xcluster "
                "lui-même sur `/app.apk` dès que l'accès web est ouvert. Il n'est jamais téléchargé chez un tiers : voir [Notifications et application téléphone](page:notifications-apk).\n"))
    out.append("## %s {#audit}\n" % ("Audit report" if en else "Rapport d'audit"))
    out.append("The security audit report is a PDF written from reading the code: [xcluster-audit-report.pdf](xcluster-audit-report.pdf). See [Security audit](page:audit-report).\n" if en else
               "Le rapport d'audit de sécurité est un PDF écrit à partir de la lecture du code : [xcluster-audit-report.pdf](xcluster-audit-report.pdf). Voir [Audit de sécurité](page:audit-report).\n")
    out.append("## %s {#source}\n" % ("Source" if en else "Sources"))
    out.append(("The sources are in [the repository](%s); build them as described in [Install](page:install#source).") % ctx.config["site"]["repo"] if en else
               ("Les sources sont dans le [dépôt](%s) ; compilez-les comme décrit dans [Installation](page:install#source).") % ctx.config["site"]["repo"])
    return "\n".join(out)

def pages(ctx: object) -> list[dict]:
    return [
        {"slug": "changelog", "section": "resources", "order": 20,
         "en": {"title": "Changelog", "summary": "What changed in each version, newest first - generated from the CHANGELOG.", "keywords": "changelog versions history release notes commits", "md": changelog_md(ctx, "en")},
         "fr": {"title": "Historique des versions", "summary": "Ce qui a changé dans chaque version, de la plus récente à la plus ancienne - généré depuis le CHANGELOG.", "keywords": "changelog historique versions notes de version commits", "md": changelog_md(ctx, "fr")}},
        {"slug": "versions", "section": "reference", "order": 70,
         "en": {"title": "Versions and commits", "summary": "The version and commit of this documentation, the requirements, and the commit of each version.", "keywords": "versions commit hash requirements build", "md": versions_md(ctx, "en")},
         "fr": {"title": "Versions et commits", "summary": "La version et le commit de cette documentation, les prérequis, et le commit de chaque version.", "keywords": "versions commit hash prérequis build", "md": versions_md(ctx, "fr")}},
        {"slug": "downloads", "section": "resources", "order": 10,
         "en": {"title": "Downloads", "summary": "The packages, the install script, the Android app, the audit report - with versions and sizes.", "keywords": "downloads install script apk rpm deb audit pdf", "md": downloads_md(ctx, "en")},
         "fr": {"title": "Téléchargements", "summary": "Les paquets, le script d'installation, l'application Android, le rapport d'audit - avec versions et tailles.", "keywords": "téléchargements script installation apk rpm deb audit pdf", "md": downloads_md(ctx, "fr")}},
    ]
