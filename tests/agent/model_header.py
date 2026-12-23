#!/usr/bin/env python3
# The model shown is the one that answers: a change asked shows both until the first answer of the new one, a change mid-turn (two in one
# turn too) is followed request by request, a costly change not allowed yet changes nothing, the running turn keeps the price of each request.
# Usage: tests/agent/model_header.py [path/to/xcluster]   (default: <repository>/xcluster)
"""The model of a session, as shown."""
import sys
sys.path.insert(0, __file__.rsplit("/", 2)[0] + "/harness")
import fake_harness
from fake_harness import Core, check

c = Core("model-header", '[ui]\nnotify = false\nmachine_days = 0\n[commands]\nclaude = "{AGENT}"\n', "fake_claude_models.py")
try:
    c.start("--no-global")
    sid = c.spawn("work", "hello", backend="claude/opus")

    def shown() -> str:
        return c.listed(sid).get("model_label", "")

    def answers(label: str, state: str = "idle") -> bool:
        return c.wait(lambda: shown() == label and c.listed(sid).get("state") == state, 20, 0.2)

    check("the model of the first answer", answers("claude/claude-opus-5-6"), shown())
    c.ask({"cmd": "model", "session": sid, "model": "haiku", "origin": "mcp"})
    check("a change while idle: asked and in use both shown", c.wait(lambda: shown() == "claude/claude-opus-5-6 -> haiku", 20, 0.2), shown())
    c.ask({"cmd": "send", "session": sid, "text": "again"})
    check("     the new one only from its first answer", answers("claude/claude-haiku-5-5"), shown())
    c.ask({"cmd": "model", "session": sid, "model": "sonnet"})
    c.ask({"cmd": "send", "session": sid, "text": "hold"})
    check("a turn on the new model", answers("claude/claude-sonnet-5-6", "working"), shown())
    before = c.log().count("SET_MODEL opus")
    c.ask({"cmd": "model", "session": sid, "model": "opus", "origin": "mcp"})
    check("a costly change of the global session, not allowed yet: nothing changes", shown() == "claude/claude-sonnet-5-6"
          and c.log().count("SET_MODEL opus") == before, shown())
    for asked in (c.ask({"cmd": "status", "session": sid}).get("data") or {}).get("permissions", []): # the question it left: no
        c.ask({"cmd": "allow", "session": sid, "request_id": asked["request_id"], "behavior": "deny"})
    check("     denied: still nothing changes", shown() == "claude/claude-sonnet-5-6" and c.log().count("SET_MODEL opus") == before, shown())
    c.ask({"cmd": "model", "session": sid, "model": "opus"})
    check("a change while working: both shown", c.wait(lambda: shown() == "claude/claude-sonnet-5-6 -> opus", 20, 0.2), shown())
    c.ask({"cmd": "model", "session": sid, "model": "haiku"})
    check("     a second change in the same turn", c.wait(lambda: shown() == "claude/claude-sonnet-5-6 -> haiku", 20, 0.2), shown())
    open(f"{c.T}/go-1", "w", encoding="utf-8").close()
    check("     followed at its next request, the turn still running", answers("claude/claude-haiku-5-5", "working"), shown())
    cost = c.listed(sid).get("turn_cost") or {}
    check("     each request priced at its own model", abs(cost.get("usd", 0) - 2.1) < 1e-3, str(cost))
    open(f"{c.T}/go-2", "w", encoding="utf-8").close()
    check("     after the turn: the model in use", answers("claude/claude-haiku-5-5"), f"{shown()} {c.listed(sid).get('state')}")
    c.stop()
    c.start("--no-global")
    check("restored: the model asked and the one in use never disagree", c.wait(lambda: "->" not in shown() and "haiku" in shown(), 20, 0.2), shown())
finally:
    c.clean()
fake_harness.finish()
