#!/usr/bin/env python3
# The glossary of the translated view (templates/glossary.txt, templates/translate.py): a fake engine that mangles every
# word it does not know, then the real translator; the shipped terms EN -> FR and back, marks lost, the user's entries and
# the live names through a core; the real Bergamot model when installed ($XCLUSTER_MT_DIR, else xcluster's mt folder).
# Usage: tests/desktop/glossary.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The terms no engine may translate on its own."""
import importlib.util
import json
import os
import pathlib
import re
import shutil
import stat
import subprocess
import sys
import tempfile
import types
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

sys.dont_write_bytecode = True

TEMPLATES = pathlib.Path(__file__).resolve().parent.parent.parent / "templates"

# ===== Fake engine =====
WORDS = {"the": "le", "a": "une", "is": "est", "ask": "demandez", "to": "de", "global": "mondial", "sub-global": "sous-mondial",
         "session": "séance", "spawn": "frayer", "working": "au travail", "la": "the", "est": "is", "prête": "ready"}
FAKE = "class Fake:\n    WORDS = " + repr(WORDS) + r'''

    def translate(self, segments):
        out = []
        for text in segments:
            if "crooked" in text.lower():
                out.append("Sont-ils bons en l' sont ?")
                continue
            if "drop" in text.lower():
                text = re.sub(r"XQ\d+", "", text)
            out.append(re.sub(r"[A-Za-zÀ-ÿ][\w-]*", lambda m: m.group(0) if m.group(0).startswith("XQ")
                              else self.WORDS.get(m.group(0).lower(), m.group(0) + "eur"), text))
        return out
'''
ENGINE = '''#!/usr/bin/env python3
import importlib.util, re, sys
sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location("translate", sys.argv[1])
translate = importlib.util.module_from_spec(spec)
spec.loader.exec_module(translate)

''' + FAKE + '''
translate.make = lambda *_args: Fake()
sys.argv = sys.argv[1:]
sys.exit(translate.main())
'''
CONFIG = ('[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[commands]\nclaude = "{AGENT}"\n'
          '[language]\nview = "local"\nengine = "bergamot"\nmt_dir = "{T}/mt"\n')

def load(glossary: pathlib.Path) -> types.ModuleType:
    os.environ["XCLUSTER_GLOSSARY"] = str(glossary)
    os.environ["XCLUSTER_CONFIG_DIR"] = str(glossary.parent)
    spec = importlib.util.spec_from_file_location("translate", TEMPLATES / "translate.py")
    assert spec and spec.loader
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    fake: dict = {"re": re}
    exec(FAKE, fake)
    setattr(module, "make", lambda *_: fake["Fake"]())
    return module

def translator() -> None:
    folder = pathlib.Path(tempfile.mkdtemp(prefix="xc-glossary-"))
    shipped = (TEMPLATES / "glossary.txt").read_text(encoding="utf-8")
    (folder / "glossary.txt").write_text(shipped + "\nzorblax (name)\nwork (name)\n", encoding="utf-8")
    tr = load(folder / "glossary.txt")
    fr = tr.Translator("en2fr", "bergamot", cache=False)
    en = tr.Translator("fr2en", "bergamot", cache=False)

    done = fr.translate("Ask the sub-global to spawn a session.")
    check(f"sub-global, spawn and session: the glossary's: {done}", "sub-global" in done and "lancer" in done and "session" in done
          and "mondial" not in done and "séance" not in done)
    kept = [t.source for t in tr.parse_glossary(shipped.splitlines()) if not t.french]
    broken = [term for term in kept if term not in fr.translate(f"Ask the {term} now.")]
    check(f"every kept term of the shipped list stays: {broken}", not broken)
    fixed = [t for t in tr.parse_glossary(shipped.splitlines()) if t.french and "fr2en" not in t.flags]
    wrong = [(t.source, fr.translate(f"Ask: {t.source}.")) for t in fixed if t.french not in fr.translate(f"Ask: {t.source}.")]
    check(f"every fixed term of the shipped list written its way: {wrong}", not wrong)
    done = fr.translate("The sub-session is working.")
    check(f"a feminine term: its article agreed: {done}", "la sous-session" in done.lower())
    done = fr.translate("Sub-sessions. SUB-GLOBAL. Sub global. subglobal.")
    check(f"plural, case, hyphen and space variants: {done}", all(x in done for x in ("Sous-sessions", "SUB-GLOBAL", "Sub global", "subglobal")))
    done = fr.translate("globally")
    check(f"whole words only: {done}", done == "globallyeur")
    done = fr.translate("The work is done in session work, ask zorblax.")
    check(f"a live name; one that is a plain word only where it names something: {done}", "zorblax" in done and "session work" in done
          and "workeur" in done)
    done = fr.translate("Ask `the code`, ::zorblax, $bugfix, %model, /clear and src/a/b.cpp XQ3")
    check(f"code, names, paths and a literal mark kept: {done}", all(x in done for x in ("`the code`", "::zorblax", "$bugfix", "%model", "/clear", "src/a/b.cpp", "XQ3")))
    done = fr.translate("drop the sub-global now")
    check(f"marks lost: done again without them, the term repaired: {done}", "sub-global" in done and "mondial" not in done)
    done = fr.translate("Please drop `run me` now.")
    check(f"nothing can be repaired: the sentence in its own words: {done}", done == "Please drop `run me` now.")
    done = fr.translate("Is it crooked?")
    check(f"a sentence the engine broke: nothing shown in its place: {done!r}", done == "")
    done = fr.translate("The session. Is it crooked?")
    check(f"one broken sentence of several: in its own words: {done}", done.endswith("Is it crooked?") and "le" in done.lower())
    check("elisions of real French are not broken ones", not any(tr.broken(said, "x") for said in ("l'état", "qu'elle", "d'abord", "'c' ou `l'`")))
    done = en.translate("la sous-session est prête")
    check(f"French to English: the term back: {done}", "sub-session" in done)

    (folder / "glossary.txt").write_text(shipped + "\nparser = analyseur\n-session\nbuild = construction (f)\n", encoding="utf-8")
    fr = tr.Translator("en2fr", "bergamot", cache=False)
    done = fr.translate("The build of the parser session.")
    check(f"your entries added, changed and removed, over the shipped ones: {done}", "analyseur" in done and "la construction" in done.lower()
          and "séance" in done)

    masked = tr.mask("en2fr", ["The sub-session and the sub-global."])[0]
    back = tr.unmask([{"held": masked["held"], "result": masked["text"], "raw": False}])[0]
    check(f"the model engine: the same marks: {masked['text']} -> {back}", "XQ0" in masked["text"] and "sub-global" in back and "sous-session" in back)
    check("a mark lost by the model: refused", tr.unmask([{"held": masked["held"], "result": "rien", "raw": False}])[0] is None)
    for name in ("XCLUSTER_GLOSSARY", "XCLUSTER_CONFIG_DIR"):
        os.environ.pop(name, None)
    shutil.rmtree(folder)

# ===== Core =====
def core() -> None:
    c = Core("glossary", CONFIG, "fake_claude.py", env={"XC_NO_TRANSLATE": ""})
    os.makedirs(f"{c.T}/mt/models/bergamot-en-fr")
    os.makedirs(f"{c.T}/mt/venv310/bin")
    with open(f"{c.T}/mt/venv310/bin/python", "w", encoding="utf-8") as out:
        out.write(ENGINE)
    os.chmod(f"{c.T}/mt/venv310/bin/python", stat.S_IRWXU)
    c.start("--no-global")
    c.spawn("zorblax", "hello")
    said = "The sub-global asked zorblax about the parser."
    known = lambda: (c.ask({"cmd": "translate", "texts": [said]}).get("data") or {}).get(said, {}).get("text", "")
    check(f"translated with the glossary and the live names: {known()}", c.wait(lambda: "sub-global" in known() and bool(re.search(r"\bzorblax\b", known())), 30))
    check("the merged list written for the script", "zorblax (name)" in open(f"{c.T}/data/glossary.txt", encoding="utf-8").read())
    c.ask({"cmd": "settings_set", "section": "language", "key": "glossary", "value": "parser = analyseur"})
    check(f"your entry, without restart, the cached translation done again: {known()}", c.wait(lambda: "analyseur" in known(), 30))
    c.stop()
    c.clean()

# ===== Real model =====
def bergamot() -> None:
    default = os.path.join(os.environ.get("XDG_DATA_HOME", os.path.expanduser("~/.local/share")), "xcluster", "mt")
    mt = pathlib.Path(os.environ.get("XCLUSTER_MT_DIR") or default).expanduser()
    python = mt / "venv310" / "bin" / "python"
    if not python.exists() or not (mt / "models" / "bergamot-en-fr").is_dir():
        print("skipped: no Bergamot model installed (XCLUSTER_MT_DIR)")
        return
    code = ("import importlib.util, json, sys\n"
            "sys.dont_write_bytecode = True\n"
            "spec = importlib.util.spec_from_file_location('translate', sys.argv[1])\n"
            "tr = importlib.util.module_from_spec(spec)\n"
            "spec.loader.exec_module(tr)\n"
            "t = tr.Translator('en2fr', 'bergamot', cache=False)\n"
            "print(json.dumps([t.translate(s) for s in json.loads(sys.argv[2])]))\n"
            "t.engine.close()\n")
    texts = ["The sub-global is working.", "Ask the sub-global to spawn a sub-session.", "The commit and the push are done."]
    env = dict(os.environ, XCLUSTER_MT_DIR=str(mt), XCLUSTER_GLOSSARY=str(TEMPLATES / "glossary.txt"))
    run = subprocess.run([str(python), "-c", code, str(TEMPLATES / "translate.py"), json.dumps(texts)], capture_output=True, text=True,
                         env=env, timeout=120)
    done = json.loads(run.stdout) if run.returncode == 0 else ["", "", ""]
    check(f"Bergamot: sub-global kept: {done}{run.stderr[-300:]}", "sub-global" in done[0] and "sub-global" in done[1] and "sous-session" in done[1])
    check(f"Bergamot: commit and push kept: {done[2]}", "commit" in done[2] and "push" in done[2])

translator()
core()
bergamot()
fake_harness.finish()
