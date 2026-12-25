+++
title = "The global session"
summary = "The session that drives the others: its prompt, the map of your computer, callbacks, fan-out, and what it may and may not do."
section = "concepts"
order = 20
keywords = "global session orchestrator mcp toolbox machine map fanout callback reply remote control start over system prompt global.md delegate_reminder dispatch reminder no-reply"
+++

The **global session** is a Claude Code session of its own (`Ctrl+G`; `[global]`: folder, model, effort, permission mode). You talk to it in plain words or by voice; it dispatches work to the [sub-sessions](page:sub-sessions) through its own MCP server and reports back. It is not a separate program: it is a session whose tools are the cluster itself.

## What it has {#has}

- A **system prompt** `~/.config/xcluster/global.md`, written once and yours to edit (settings *Global session > System prompt*; it restarts on the same conversation), added to your global `CLAUDE.md`. It ends with a compact **toolbox**: the MCP tools by family and when to use each. Rendering and routing guides come from the binary (`rendering.md`, `routing.md`).
- The **map of your computer** `machine.md`: you, your OS and hardware, tools and versions, shell aliases (the dangerous ones and the ones replacing a common command), git identity, Claude Code config, containers, SSH hosts and the git repositories of your home folder. Local only; read when a request touches a local project or the system. Note that what it reads is sent to its API provider.
- The **tools** of [the MCP server](page:mcp-tools) `xcluster mcp`, allowed without a prompt but bounded (see [Security](page:security#global)).

## How it works with the others {#callbacks}

- It sends a prompt with `session_send`; the answer **comes back to it** as `[reply from <name> (<id>)]` when the sub-session is done. It never polls (`session_read` re-reads a whole context).
- Every end of a turn started for it calls it back once: the first prompt of a spawn, a task of the queue, an API error (`[error from ...]`), an interrupted turn, an agent that exited, a background task that completes.
- **Several projects at once**: a request touching several projects becomes a group (`session_fanout`): a task per project (sessions or folders created for them, up to a pattern `match`), a chain (`after`), a wait it chooses (`all`, `first`, `count`, with a timeout), a failed task tried once more. It is woken **once** with all the answers and merges them (`merge: session` for a big merge, `table` for a comparison). `[sessions] max_parallel` sub-sessions work at once; the rest wait in the [task queue](page:tasks-schedules).
- Between sessions it speaks tersely (`key: value` lines, compact JSON without empty fields), like `rtk`: what you read stays normal.
- `xcluster send` / `xcluster spawn` typed in its own shell (instead of its tools) answer back the same, under its limits (`--no-reply`: not).

## Kept a dispatcher {#dispatch}

The work of a project (reading its code, edits, builds, tests, research) goes to the sub-session of that project; the global session does it itself only for an answer it already has, one or two basic commands on a known path, or when you ask it to. `[agent] delegate_reminder` (*Agent > Global session: dispatch reminder*) reminds it with a hidden `<xcluster-reminder>`, never shown in its transcript:

| Value | When |
| --- | --- |
| `both` (default) | the two below |
| `prompt` | with each prompt you send it (never with a callback), ~100 tokens |
| `work` | once a turn, at its next step, when it does the work itself: an edit out of its folder, a build, a test, five reads or commands |
| `off` | never |

## Answers relayed {#relay}

A session's answers, questions, permissions and errors always reach who started it. The rest follows `[agent] report_rule`, per session with `session_spawn` / `session_set_mode` / `/report`: `session` (default: the end of its background work and what it sends up), `end`, `all` (every turn), `none`, capped by `report_max`. A parent may subscribe to the steps, errors or ends of a child, and take the results of its xcluster jobs without waking it (`job_report`). The step of a wait stays in its session (`session_status` gives the last kept text and its time); background work that died without waking its session is told once.

`relay_batch` (3 s; 0: at once) joins the answers arriving together into one prompt. `[agent] replies_wait` (off): an answer whose background still runs, with no question, is read with the next prompt instead of starting a turn.

## What it may and may not do {#rights}

It can spawn, prompt, interrupt, close, restore, rename, move, describe and categorise sessions, change modes and models within your [policy](page:permissions-models), manage tasks, schedules and jobs, show displays and pins, read and change most settings. It never changes the **protected settings**, and a few powers are off until you allow them: forking sessions (`global_fork`), editing a sub-session's conversation (`global_edit`), rewriting its own system prompt (`rewrite_global_prompt`), answering the agents' questions for you (`global_answers`). Autonomy follows its prompt: what you ask explicitly is done without asking again; what it decides alone is proposed first.

## Staying alive {#alive}

It stays: if its process ends by itself it starts again on its conversation (once a minute at most). **Start over** (palette) sends every sub-session to the trash, stops the queued tasks and groups, and starts a new conversation, after a yes / no. **Wipe everything (sensitive)** (palette, `wipe` typed to confirm) keeps nothing: every session and the trash deleted for good, their logs, attachments, pictures, prompt history, drafts and the conversations Claude Code kept of them overwritten with zeros then removed, the memory of the global session too, their texts zeroed in the memory of the core; never an agent's to run. `/clear` only starts the context of claude again; the transcript stays. **Remote Control** (`remote on`) puts the global session itself on claude.ai and the Claude app, live both ways.

## Its permission mode {#mode}

By default it runs in `bypassPermissions` (`[global] permission_mode`): it never asks, which is the point of an orchestrator and its risk, because a prompt injected in a sub-session (a web page it read) comes back to it as a reply. Setting `auto` makes it ask before a command; the MCP tools of xcluster stay bounded either way.
