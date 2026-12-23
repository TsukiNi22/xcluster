#!/usr/bin/env python3
# The translated view ([language]): the core translates the English answers with a local engine (a fake one here: models/,
# venv310/bin/python of its own mt_dir), caches them, tells its state; the sessions are told to answer in English; a prompt
# typed in French goes to the model in English ([language] prompts); view off: nothing translated.
# Usage: tests/desktop/translate_view.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The translated view and the language of the answers."""
import json
import os
import stat
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

ENGINE = '''#!/usr/bin/env python3
import json, sys
mode, direction, source, result = sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5]
texts = json.load(open(source, encoding="utf-8"))
mark = "FR: " if direction == "en2fr" else "EN: "
json.dump(["" if "engine fails" in t else mark + t for t in texts], open(result, "w", encoding="utf-8"))
'''
CONFIG = ('[ui]\nnotify = false\nmachine_days = 0\n[autonome]\nidle_minutes = 0\n[commands]\nclaude = "{AGENT}"\n'
          '[language]\nview = "local"\nengine = "bergamot"\nmt_dir = "{T}/mt"\nprompts = true\n')
TEXT = "The build failed in the parser and the tests are not run."
REPORT = "# Report\n\nThe parser is fixed and the tests pass on the main branch.\n\n```cpp\nint main() { return 0; }\n```\n\n| a | b |\n|---|---|\n| 1 | 2 |\n"

def engine(T: str) -> None:
    os.makedirs(f"{T}/mt/models/bergamot-en-fr")
    os.makedirs(f"{T}/mt/venv310/bin")
    with open(f"{T}/mt/venv310/bin/python", "w", encoding="utf-8") as out:
        out.write(ENGINE)
    os.chmod(f"{T}/mt/venv310/bin/python", stat.S_IRWXU)

c = Core("translate-view", CONFIG, "fake_claude.py", env={"XC_NO_TRANSLATE": ""})
engine(c.T)
c.start("--no-global")
first = c.ask({"cmd": "translate", "texts": [TEXT, "```cpp\nint main();\n```", "le build a planté"], "state": True}).get("data") or {}
check(f"its state: the local engine: {first}", str(first.get("state", "")).startswith("local bergamot"))
known = lambda: (c.ask({"cmd": "translate", "texts": [TEXT]}).get("data") or {}).get(TEXT, {})
check(f"translated by the engine: {known()}", c.wait(lambda: known().get("text") == "FR: " + TEXT, 20) and known().get("engine") == "local")
later = c.ask({"cmd": "translate", "texts": ["```cpp\nint main();\n```", "le build a planté"]}).get("data")
check(f"code and French text left as they are: {later}", later == {})
check("kept in its cache", c.wait(lambda: os.path.exists(f"{c.T}/data/translations.json") and "FR: " in open(f"{c.T}/data/translations.json", encoding="utf-8").read(), 10))
sid = c.spawn("work", "hello")
check("the session told to answer in English", c.wait(lambda: "Language of your answers" in c.log(), 15), c.log()[-400:])
sent = c.ask({"cmd": "send", "session": sid, "raw": True, "origin": "tty", "text": "corrige le bug du parseur et lance les tests"})
check(f"a French prompt: translated first: {sent}", (sent.get("data") or {}).get("translating") is True)
check("the model gets it in English", c.wait(lambda: any("EN: corrige le bug" in p for p in c.prompts()), 20), str(c.prompts()[-3:]))
with open(f"{c.T}/work/report.md", "w", encoding="utf-8") as out:
    out.write(REPORT)
report = lambda: (c.ask({"cmd": "translate", "report": f"{c.T}/work/report.md"}).get("data") or {}).get("report", "")
check(f"a report: translated whole once its blocks are known: {report()}", c.wait(lambda: report() != "", 20))
done = open(report(), encoding="utf-8").read() if report() else ""
check(f"its prose translated, its code and its table kept: {done}", "FR: The parser is fixed and the tests pass on the main branch." in done
      and "```cpp\nint main() { return 0; }\n```" in done and "| 1 | 2 |" in done)
refused = c.ask({"cmd": "translate", "report": f"{c.T}/work/report.md", "origin": "web"}).get("data") or {}
check(f"a device never asks a report by path: {refused}", "report" not in refused)
c.stop()
c.clean()

# fallback: the engine first, the model only where it failed
c = Core("translate-fallback", CONFIG.replace('view = "local"', 'view = "fallback"'), "fake_claude.py", env={"FAKE_ONESHOT": "MODEL:", "XC_NO_TRANSLATE": ""})
engine(c.T)
c.start("--no-global")
FAILS = "This sentence is one the engine fails on, so the model is asked for it."
seen = lambda text: (c.ask({"cmd": "translate", "texts": [text]}).get("data") or {}).get(text, {})
check(f"fallback: the engine's own: {seen(TEXT)}", c.wait(lambda: seen(TEXT).get("engine") == "local", 20))
check(f"fallback: the model where the engine failed: {seen(FAILS)}", c.wait(lambda: seen(FAILS).get("engine") == "model" and seen(FAILS).get("text", "").startswith("MODEL:"), 30))
check("fallback: the model never asked for the engine's", sum(TEXT[:30] in line for line in c.log().splitlines() if line.startswith("ONESHOT")) == 0, c.log()[-300:])
c.stop()
c.clean()

# view off: nothing translated; no engine: said in its state
c = Core("translate-off", CONFIG.replace('view = "local"', 'view = "off"'), "fake_claude.py")
c.start("--no-global")
off = c.ask({"cmd": "translate", "texts": [TEXT], "state": True}).get("data") or {}
check(f"view off: nothing: {off}", off.get("state") == "off" and off.get("known") == {})
c.stop()
c.clean()
c = Core("translate-none", CONFIG, "fake_claude.py", env={"XC_NO_TRANSLATE": ""})
c.start("--no-global")
none = c.ask({"cmd": "translate", "texts": [TEXT], "state": True}).get("data") or {}
check(f"no engine installed: told why: {none}", "no local engine" in str(none.get("state", "")) and none.get("known") == {})
c.stop()
c.clean()
fake_harness.finish()
