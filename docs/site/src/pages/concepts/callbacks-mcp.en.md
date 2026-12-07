+++
title = "Callbacks, questions and the MCP"
summary = "How answers come back, how the agents' questions are handled, the MCP server and its settings page."
section = "concepts"
order = 100
keywords = "callback reply mcp server questions askuserquestion permission review chat global answers mcp_tools custom servers job tasks"
+++

## Callbacks {#callbacks}

Nothing in xcluster polls. When the global session sends a prompt (`session_send`, `session_spawn`, `xcluster send` / `xcluster spawn` typed in its own shell, a task, a job) the result **comes back to it** as a message it can read:

| Message | When |
|---|---|
| `[reply from <name> (<id>)] ...` | a sub-session finished the turn started for the global session |
| `[reply from ...]` with a note | a later turn the agent started by itself, when a background task completes - or xcluster woke it with the `<task-notification>` of its command done or killed, a `[job ...]` / `[tasks]` result: its real result after a "waiting for my build" answer (that answer noted "its background still runs"). A background task ending during another turn (the user's, a keep-warm wake-up) makes the end of that turn its result, told the same way |
| `[closed: ...]` / `[stopped: ...]` | the session was closed before it answered / its agent stopped: no answer will come. `[stopped: ...]` also comes after the answer when something ran in the background, and names what stopped with it |
| `[status from <name> (<id>)] ...` | a sub-session telling something now, before the end of its turn (its tool `report_status`, one every 30 s) |
| `[error from ...]` | an API error (a limit, the weekly limit...) |
| `[interrupted: ...]` | an interrupted turn or an agent that exited |
| `[job jN finished\|failed\|killed]` | a job added by `jobs_add`, with exit code, duration, tail |
| `[tasks] ...` | the result of a task, to the sub-session that queued it |
| `[form "<title>" (<id>) filled by the user] {...}` | a display form you submitted |

The callback owed goes with its turn: a turn of the user ending while the prompt of the global session waits in the queue is not its answer. It is not dropped when the session told is away for a moment (starting again): tried for two minutes, then a notice. A shell or an agent of the background that ends or is killed is also a line of the conversation, its last output kept in its log (`F7`), even when no model says anything about it.

What no session can tell (a process outside, a deploy, a time) has its own wake-up: `task_add` with `on_event` and `schedule_add`; the system prompts tell the agents to ask for one rather than promise to look later. The end of a turn woken that way (a schedule, a task a session queued for itself) goes to whoever follows the session, like a background task done.

`reply: false` opts out of a callback. The tests `callbacks.sh`, `send_prompt.sh` and `callbacks_background.py` check the behaviour with a fake `claude`.

## Questions of the agents {#questions}

An agent can ask a question (`AskUserQuestion` of Claude Code, even in `bypassPermissions`). It shows as a **popup** on the session shown, in every interface: one question at a time with its options, `1`-`9` to pick, Enter to validate, `Other` to type, Esc to decline; several choices tick with Enter or Space (Enter on **Other** too: it ticks / unticks it, never goes on), and a **Next →** row after `Other` (*Review →* / *Submit →* on the last question, like Claude Code) goes on with the ticks kept. What is written on **Other** stays without Enter, in every interface: an arrow away, another question and back, the page drawn again; it is an answer once validated.

- **One at a time for the whole cluster**, shared by keys, mouse, voice and web page. The question of a sub-session is shown on the global session (`[sessions] questions_to_global`, on) with the sub-session's own view greyed.
- **Review**: after the last question every answer is shown on one page: *Submit*, *Cancel*, or back to edit. Taller than 3/5 of the screen (long answers, many questions), its answers scroll and *Submit* / *Cancel* stay in sight: `↑` / `↓`, `PgUp` / `PgDn`, `Home` / `End` or the wheel over them in the terminal (`▲ n line(s) above`, `▼ n more line(s)`; `←` still goes back to edit), a pane that scrolls in the window and the web page.
- **Chat about this** (`Alt+C`, a button, a field): talk about the question with a small model (`[sessions] chat_model`: empty haiku for Anthropic, `session` the model of the session, `<provider>/<model>`, or a model alone: `sonnet`, `claude-sonnet-5-5` of Anthropic, another of the provider of the session) without touching the conversation (no fork, no resume): one call per message with the questions, where you are in the popup and what each question holds (answered, ticked, typed on Other, its notes, empty), the last messages of the session and of the chat, never the whole conversation; its own commands, never sent to its model nor to the session: `/clear` empties it, `/model [name]` shows or sets its model for this chat only (`/model default`: back to `chat_model`), `/help` (in the terminal `/` completes these, never the commands of the session); short answers (6 lines at most), its line `✻ thinking… 8s · ↓ 120 tokens` while one comes (its tokens as they stream); shared by the interfaces. Asked to fill them (*fill them*, *tick the second one*), it ticks options, writes on **Other** and opens a question or the review - never sends: the first time it asks (`⚠ the chat would fill: ...`, `Alt+Y` allow and remember for these questions, `Alt+D` ignore, asked again next time; **Allow** / **Ignore** in the window and the page).
- **A note on an option** (`n` on it, a `✎` button in the window and the page): written under the option and sent with its answer (`Red (note: warm tones)`), on a multi choice too - only the options chosen send theirs.
- **Tell the session** (`Alt+R`, a **Tell the session** button and field; the tool `ask` of xcluster): write to the session that asks, in its own conversation (no fork): its call of `ask` returns your message, the popup stays open, and the session rewrites, adds or removes questions, options and recommendations in place (`ask` with `update`; a reply of its own shown in the popup, `⟲ <name> ›`). While it rewrites them the session is *working*: the popup shows its turn live (its step, time, tokens, tools) instead of a fixed sentence, like its line under its transcript; it waits again once it gives the new questions. Your answers follow at its choice: kept silently on a question that did not change, kept and marked with a yellow `⚠` on a reworded one (until you validate it again), cleared on a question of another meaning, which is shown to you. Answers given while no call waits (it answered in its conversation, its call ended) go to it as a prompt.
- **A whole session about it** (`Alt+S`, a **Session** button): a new session with the model of the session asking, the questions, its last messages and the chat in its first prompt - tables, code, pictures, no length - told to help you choose, never to answer them itself nor to change files. Never a fork; the question waits for your answer.
- **Like the prompt** (terminal): **Other** and the chat are the editor of the prompt right in the popup - the completion of `@files`, `/skills`, `::sessions` (its list under the field), colours, long pastes and pictures of the clipboard (`Ctrl+V`) as blocks, `Alt+Enter` new lines, `Ctrl+E` the field in `$EDITOR`. The prompt typed before waits aside and comes back once the field is left; a field left keeps its blocks. The answer gets the pasted texts whole and the pictures by their path.
- **Never locked**: the popup only takes its own keys. The keys of xcluster still work over it (`F9` the settings, `Ctrl+T` a new session, `Ctrl+N` / `Alt+P` another session, `Alt+G` the graph, `Ctrl+K` the palette...), and so does a click outside it in the terminal - the screen behind answers the mouse as without the popup (lit under it, its wheel, its right click menus); the question waits and its popup comes back while its session is shown. **Later** (`Alt+Q`, a button in the window and the web page) puts it aside: a chip `? <name> asks` in the bar (the window: under the transcript), `Alt+Q` or a click brings it back from any session, and it comes back by itself once its session is left and shown again. The window's dialog is not modal: the window behind stays usable while it is open.
- **The global session answers** for you when you press `Ctrl+G` (terminal), *Global answers* (window, web page, notification) or say *la globale*: it chooses from the conversation, the project and the map of your computer and tells you what it answered. The popup stays open meanwhile with the global session's turn **live**, like the line of a session: its step (thinking, writing, a tool running...), its time, the time and tokens of its turn, its tools with their input (put aside: in the question bar); you may still answer yourself, it closes once the global session answered, and comes back to you with its last words if its turn ends without an answer. `[sessions] global_answers` (off) lets it be told the questions and choose by itself.
- **By voice**: a number or the label of an option, *next*, *back*, *other ...*, *cancel*.
- **No limit of 4** (`[agent] questions`, `xcluster` by default): the agents of the claude driver ask through the tool `ask` of the MCP of xcluster instead of `AskUserQuestion` (taken away from them), in the same popup, with as many questions and options as the choice needs. `[agent] question_count` (8) and `question_options` (12) are your sizes (0: no limit): they are told to the agent in the description of the tool and in its system prompt (a section "Questions to the user": never `AskUserQuestion`, even when a skill names it), and a bigger question is refused with the reason so it asks again smaller. The list of options scrolls (`1`-`9`, `0` for the tenth), the call of the agent waits as long as you take (`MCP_TOOL_TIMEOUT` and `CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT`: a day unless set, and a progress every minute: Claude Code never drops it as silent), a stopped turn closes the popup; the same questions asked again by the agent while their popup waits go on in that popup, what you chose and typed kept. **A restart or an update** of xcluster loses nothing: the questions waiting are kept in `asks.json` with their popup (answers, text on Other, chat); an update never asks them again: the agent is told in a few words that they stay open and its turn stops (no refusal, no new question written), the popup stays open while the update waits and after it, open again once their session runs, and your answers go to the session as a prompt - it goes on without asking them again. `questions = "claude"` gives `AskUserQuestion` back (4 questions of 2-4 options).
- **Questions in categories** (a big round, like a `/clarify` of dozens of questions): the tool `ask` takes `categories: [{name, description, questions}]` instead of `questions`, each category held to your sizes and at most `[agent] question_categories` (8, 0: no limit, 50 at most) of them. The popup opens on a **menu**: each category ✓ answered, ◐ partial (k/K) or ○ empty, with its description; the arrows go through the categories, *Next* and *Submit*, Enter (a click, a digit) goes into a category, *Next* into the next one not finished and *Review all* once everything is answered (every answer by category). In a category the questions go as usual and its last one leads to its review with *Done* (a single question: straight back to the menu); Esc or *Menu* goes back to the menu. *Submit* sends every answer at once after a confirmation listing the categories left; the agent gets them grouped by category, a question left told as `(not answered)`. The chat (Alt+C), the session about the questions (Alt+S) and the global answers (Ctrl+G) see the categories and where you are (the chat can open the menu and fill any question by its number across the categories); the window shows a tab per category, the page and the app the same menu.
- **Previews** on every option: an option without one shows its label and its whole description in the preview pane. One taller than its pane scrolls (terminal): `Ctrl+↑` / `Ctrl+↓` or the wheel over it - the chat keeps `PgUp` / `PgDn`.
- **Markdown in the questions**: the question, the labels and descriptions of the options, the chat about them and the answer typed in *Other* are drawn as Markdown in every interface (bold, italic, inline code, links, `::name` links to a session, bullets, short tables, fenced code). A click on a link opens it (a `::name`: that session shown) and never chooses the option of its row.

The **safety check of Claude Code** (a removal it cannot resolve) can only be approved by a person: a sub-session in `bypassPermissions` asks the global session (`bypass_to_global`, on), which asks you when unsure.

## The MCP server {#mcp}

The global session has the MCP server `xcluster mcp`, whose tools are listed in the [MCP tools reference](page:mcp-tools) (generated from the code). A sub-session of the claude driver gets a smaller one (`task_*`, `schedule_*`, job tools) scoped to what it created.

**Settings > MCP** (`F9 > MCP`) lists every tool with what it does and an on / off switch (`[mcp_tools] <tool> = false`: refused at once with a message, left out of its tool list at its next start), and the **custom MCP servers** it gets too (`[mcp] servers`: `"name: command args"` for a local program or `"name: https://url"`), written in its MCP config at its next start. Adding a server is a protected setting, confirmed at save.

The tools are allowed without a prompt (`--allowedTools mcp__xcluster`); what they may do is bounded: see [Security](page:security#global).

**Answers kept small.** Every answer fits a budget taken from what is left of the context of the session that asks (a tenth of it, 1.5k to 8k tokens; 6k when unknown): past it the biggest lists are shortened (the end of a transcript kept), then the longest texts cut, and a second block says what was cut, what it weighed, the caller's context and how to ask for less. `answer_tokens: N` sets another budget, `full: true` gives the whole answer. `session_list` gives each session in short (`detail: true` for every field); `session_transcript` and `session_messages` take `query` (every word, any case), `kinds`, `from` / `count` and `max_chars` (2000 by default); `search` takes `session`, `limit` and `max_chars`. `summarize` has a small model (haiku for Anthropic, no tool, nothing kept) read a session, a conversation of another agent, a file or a text and gives back its gist; `session_context` with `summarize: true` briefs a session with that gist instead of up to 60k characters. Sub-sessions get `summarize` too (files and texts).

**Code mode** (`[mcp] code_mode`: `auto` by default, `on`, `off`; **Settings > MCP**). The tool `execute` runs one Python script that calls the tools and only what it prints comes back: `xc("tool", **args)` gives the whole answer of a tool of xcluster as data, `call("server", "tool", **args)` reaches a custom server (a small MCP client, stdio and HTTP), `pmap(server, tool, [args, ...])` runs many at once (a `ToolError` in place of each failed one); a second block tells the calls, what the script read and what it printed. `search_tools` finds a tool and its arguments (with what its answers weigh). On, only a few tools stay direct - a base (`ask`, `session_send`, `session_spawn`, `session_status`, `session_wait`, `notify`) and the ones learned (called alone, small) - the others go through `execute`.

| | What decides |
|---|---|
| auto, turned on | its last turns with these tools made 3+ calls or got a big answer (4k tokens), scripts would save a quarter of what they read (3k tokens at least) |
| auto, turned off | its last 5 scripts saved less than a tenth of what they read, or 15 turns without a script |
| a tool kept direct | called alone in half its turns at least, 800 tokens an answer at most (3 turns), 10 at most |
| a custom server kept direct | named in `[mcp] direct_servers` (Blender, Roblox Studio: their tools already run code), or its scripts made single small calls (5 scripts) |

The profile (`<data>/code-mode.json`: each turn of the global session a batch) is shown by **Settings > MCP > Code mode: what it learned** (the palette `code_mode`; `code_mode_reset` forgets it). A switch needs no restart: the client is told at once (`notifications/tools/list_changed`) and the model by the next answer; a hidden tool still answers, `execute` once off is refused with why. Only when the global session runs in `bypassPermissions`: a script runs with your rights, like its shell. The custom servers go through scripts too (`[mcp] code_external`, their tools out of its list, started only when a script uses them) from its next start.

## Routes of the servers and profiles {#code-routes}

Each custom server (`[mcp] servers`) has a **route**, written in the MCP config of the global session at each of its starts (a restart for a change of settings too):

| Route | The server |
|---|---|
| `internal` | reached by xcluster's `execute` (`call("name", "tool", ...)`), its tools out of the list; `direct` without a script runner (not in `bypassPermissions`, code mode `off`) |
| `external` | driven by the **code-mode skill** (`~/.claude/skills/code-mode`): put in its `servers.json` (origin `xcluster`, taken back once the route changes) and its `codemode` server given to the global session (unless Claude Code already has it); `direct` without the skill |
| `direct` | its tools in the list of the global session |
| `auto` | learned, as before: `internal` unless `[mcp] code_external` is off, its name is in `[mcp] direct_servers` or its scripts made single small calls |

What decides, first found: the `mode:` of a **profile** that applies to the server, the server's own route (`[mcp_sources] name = "..."`), the route of all (`[mcp] code_default`), else `auto`. A change of the routes is a setting taken at the start: the global session is behind until its next start ([Overview](page:settings#overview)).

**Profiles** are the code-mode skill's notes per kind of server (shipped ones in the skill's `profiles/`, yours in `~/.local/share/codemode/profiles/`, the same name wins): header lines `tools:` (it applies to a server having one of them) and / or `server:` (name patterns), an optional `mode:`, `---`, then the notes shown the first time the server comes up. Every session lists, reads and writes them with `code_profile_list`, `code_profile_read` and `code_profile_write` (a header checked: a pattern or tools, a known mode). **Settings > Code mode** shows them with the stats of both code modes - see [Settings](page:settings#code-mode).

## Shared connectors {#shared}

By default the custom servers reach the global session only. **Settings > MCP > Shared connectors** (`[mcp] shared`, protected, a confirmation first: each sub-session runs them with its own rights) gives them to the sub-sessions of every agent too, at their next start:

| Value | What the sub-sessions get |
|---|---|
| `off` (default) | nothing more (a Claude Code sub-session keeps xcluster's own server when its `[agent] sub_*` settings open it) |
| `custom` | the custom servers of `[mcp] servers`, direct (no route) |
| `all` | those and xcluster's own server with the tools of the sub-sessions (`report_status`, `ask`, `review_request`...), scoped to the session |

How each agent gets them: **Claude Code** in its MCP config (`--mcp-config`); **codex** by `-c mcp_servers.<name>.*` - a local server through `xcluster mcp-run <name>` (the server run in its place: its arguments, a key among them, stay off the command line of codex), a site by its `url`; **opencode** by its inline config (`OPENCODE_CONFIG_CONTENT`, merged over yours); **qwen** by its system settings (`QWEN_CODE_SYSTEM_SETTINGS_PATH`: a file of xcluster holding the system settings of the computer plus the servers; `mcpServers` merged with yours). Test: `tests/shared_connectors.py`.

## The docs tool {#docs}

The tool `docs` lets the global session search this documentation or open a page for you (`search`, `page`, `open`). See the [MCP tools reference](page:mcp-tools).
