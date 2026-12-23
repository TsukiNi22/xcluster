+++
title = "Team of providers and cross review"
summary = "Several providers on one task, each part on the provider of its role, and the changes of a session read by an agent of another provider; both off by default."
section = "concepts"
order = 35
keywords = "team roles provider role badge cross review review_request review_with codex claude ollama second opinion policy auto on_demand"
+++

## The idea {#idea}

Each provider has its strengths and its price. A **team** splits a task by role - a premium model plans, another provider codes, a cheap local model does the mechanical parts - and a **cross review** has the changes of one agent read by an agent of another provider, which does not share its blind spots. Both live in **Settings > Model policy** (`[policy]`, protected: the global session never changes them) and are **off by default**.

## Team by roles {#team}

| Setting | What it does |
|---|---|
| `team` (`false`) | on: the global session splits a task by role and starts each part with `session_spawn` `role`, without a backend: the one of its role |
| `roles` (`[]`) | `role=<provider>[/<model>]`, any role name: `plan=anthropic/opus`, `code=codex`, `review=anthropic/sonnet`, `cheap=ollama/qwen3` |

- A `backend` given with the role wins; an unknown role keeps the default backend. With `team` off, `role` is only a label.
- The role shows as a **discreet badge** on the session row (`code·codex`, muted, beside its category) in the terminal, the window and the web page; it is kept with the session.
- The tool `models_policy` gives the global session the roles live (`team`, `roles`, `cross_review`, `review_with`).

## Cross review {#review}

| Setting | What it does |
|---|---|
| `cross_review` (`off`) | `off`: none; `on_demand`: the tool `review_request`; `auto`: also after each turn that changed the git repository of a session |
| `review_with` (empty) | the reviewer `<provider>[/<model>]`; empty: the `review` role, else another provider than the session's (`codex` for a Claude session when it is installed, else `anthropic`) |

- `review_request` (`session`, `focus`, `backend`) queues a **one-shot task**: a session `review-<name>` with the role `review`, in the folder of the session, told to read `git status`, `git diff HEAD` and the last commits and **to edit nothing**, then to list the real problems with `file:line` and the fix, the worst first.
- Its answer goes to the session reviewed as `[review by <backend> of your changes]`: it checks each point (the reviewer may be wrong), fixes what is right and says what it did not change and why. The reviewer session is closed after.
- Who may ask: you and the global session for any session, a [sub-global](page:sub-global) for the sessions of its category, a sub-session for its own changes only.
- `auto`: the state of the repository (its commit, its changed files and their content) is kept when a session starts and at the end of each turn; a turn that changed it is reviewed by itself. Never reviewed: the global session, a sub-global, a reviewer, a turn interrupted or in error, and the turn that follows a review (its fixes) - no loop.
- A review costs a session of its own: `on_demand` is the cheap choice, `auto` suits a project where each change matters.

Test: `tests/manager/team_review.py`.
