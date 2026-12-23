+++
title = "Sub-global per category"
summary = "One lead session per category that drives the sessions of its category and reports to the global session; started only with your OK by default."
section = "concepts"
order = 30
keywords = "sub-global subglobal lead category lead_spawn lead_push leads max_leads ask auto off integrate compile git push"
+++

## The idea {#idea}

With many projects the global session knows everything and carries the context of everything. A **sub-global** is a lead for **one category** (for example `work`, `perso`, `tools`): it knows only that category, drives the sessions of its projects and reports to the global session, which keeps the overview and talks to the lead instead of each session.

```text
global
├── sub-global · work   ── session A, session B
├── sub-global · perso  ── session C
└── sub-global · tools  ── session D
```

Since 3.0.0 a sub-global is one kind of the [session trees](page:session-trees): it may also be made by `session_promote` or `session_split`, and have sub-globals under it.

## How one starts {#start}

- The global session starts it with the MCP tool `lead_spawn` (a category, why it is useful now, optionally its folder, first prompt and model) when a category has several active sessions or a long running theme - never for one session. Categories are the ones `session_describe` sets.
- **At most one** per category: asked again, the running one is given back. `[global] max_leads` (3) sub-globals alive at once at most.
- It is a sub-session named `lead-<category>`, of that category, in the folder of one of its sessions; it costs tokens like any session. Its system prompt is the sub-sessions' one plus `templates/lead.md` (its category, its rights).
- It reports with `report_status`; its first answer comes back to the global session. It is closed like any session (`session_close`) once its category is done.

## Setting {#setting}

`[global] leads` (Settings > Global session > *Sub-globals*):

| Value | What happens |
|---|---|
| `ask` (default) | the global session proposes, **you decide by a popup** (the category, its sessions, the reason); your answer comes back to it as a message |
| `auto` | started without asking, within `max_leads` (the global session still judges usefulness first) |
| `off` | never: `lead_spawn` is refused and the global session drives the category itself |

Both settings are protected: the global session cannot change them.

## Rights {#rights}

| It may | Condition |
|---|---|
| list, read, prompt, wait for, interrupt, close the sessions of its category (`session_list`, `session_status`, `session_read`, `session_send`, `session_wait`, `session_interrupt`, `session_close`) | its category only: another category or the global session is refused |
| describe them (`session_describe`: description, tags) | the category of a session stays its own: moving one out is yours or the global session's |
| create tasks and schedules for them (`task_add`, `schedule_add`...) | for the sessions of its category only; a task that starts a session follows `[agent] sub_spawn` |
| integrate and compile **once** for its category | through the [orchestrator](page:orchestrator) (`heavy_run`) when it is on, so builds still take turns |
| push (`lead_push`) | **only with your OK, asked each time**: the popup shows `git status` and the commits going out; `git push` itself is taken away from its agent |

It cannot change settings, other categories, the policy or the protected settings, nor start a sub-global. Test: `tests/session/sub_global.py`.
