#!/usr/bin/env python3
# How many queued prompts a running turn takes at a step ([sessions] queue_given): one - one a step, the next given once claude took the
# previous one; auto (the default) - every one at once when they go together (from the same one, short), else one a step.
# Usage: tests/session/queue_modes.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The queued prompts given one a step or together."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

AGENT = {"FAKE_WRITE": "1", "FAKE_TOOL": "2.5", "FAKE_STEPS": "3"}

def steps_of(log: str, texts: list[str]) -> list[int]:
    """The step each queued text was read in (0: never)."""
    step, found = 0, {}
    for line in log.splitlines():
        if line.startswith("STEP "):
            step = int(line.split()[1])
        elif line.startswith("MIDTURN "):
            found[line[len("MIDTURN "):]] = step
    return [found.get(text, 0) for text in texts]

def run(name: str, mode: str, texts: list[str]) -> tuple[Core, str, list[int]]:
    """One turn of three tools, the texts queued during its first tool; the step each one was taken at."""
    setting = f'[sessions]\nqueue_given = "{mode}"\n' if mode else ""
    c = Core(name, '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n' + setting, "fake_claude_steps.py", AGENT)
    c.start("--no-global")
    sid = c.spawn("steps", "use a tool")
    c.wait(lambda: "STEP 1" in c.log(), 15, 0.1)
    for text in texts:
        c.ask({"cmd": "send", "session": sid, "text": text})
    c.wait(lambda: c.listed(sid).get("state") == "idle" and "STEP 3" in c.log(), 30, 0.2)
    return c, sid, steps_of(c.log(), texts)

c, sid, steps = run("queue-one", "one", ["ONE-A", "ONE-B"])
try:
    check("one: the first taken at a step", steps[0] > 0, c.log())
    check("     the second at a later step", steps[1] > steps[0], c.log())
    check("     both out of the queue, never sent again", c.listed(sid).get("queued") == 0 and "ONE-B" not in c.prompts(), str(c.listed(sid)))
finally:
    c.clean()

c, sid, steps = run("queue-auto", "", ["AUTO-A", "AUTO-B"])
try:
    check("auto (default): short prompts of one origin together", steps[0] > 0 and steps[0] == steps[1], c.log())
finally:
    c.clean()

c, sid, steps = run("queue-auto-long", "", ["LONG-A " + "x" * 2100, "LONG-B"])
try:
    check("auto: a long one alone at its step", steps[0] > 0 and steps[1] > steps[0], c.log()[-600:])
    check("the core alive", c.core.poll() is None)
finally:
    c.clean()
fake_harness.finish()
