# Global session

A session of its own (`[global]`: folder, model; its provider is `[agent] provider`, a claude-driver one) with:
- its **system prompt** `~/.config/xcluster/global.md` (written once, customizable: settings page > Global session >
  *System prompt (edit)* opens it in the editor - `[ui] editor`, else nvim, vim, vi... - and starts the session again on
  the same conversation), added to the global `CLAUDE.md` (an empty file: none);
  it ends with a compact **toolbox** (`templates/global.md`: the MCP tools by family and when to use each - sessions,
  callbacks `[reply from ...]`, tasks and schedules, displays, settings - what not to do); the one of the sub-sessions
  (`templates/sessions.md`, `~/.config/xcluster/sessions.md`) tells how their answers are shown, the callback to the
  global session (compact answers), AskUserQuestion, the cluster commands and what never to do; the long details stay in
  `cluster_info` and this README (both files are copies written once, never refreshed: `config_files` shows them);
- the **map of this computer** `~/.config/xcluster/machine.md`: you (nickname, email, main editor, language of the
  answers, notes: `[user]` of the config, asked at every sync with their current value ready - Enter keeps it - or a
  suggestion: git identity, editors installed, `$LANG`),
  the OS and the hardware (CPU, memory, GPU, disks), the tools and their versions, the shell (aliases: the dangerous
  ones - locking the session, deleting files, powering off... - and the ones replacing a common command, with the
  `\cmd` form to use; functions, PATH, names of the variables), packages, git / GitHub identity, Claude Code config
  (skills, plugins, MCP servers), docker / podman images and containers, folders, language, keyboard, time zone, SSH
  hosts, and the git repositories of the home folder (5 levels, hidden folders skipped: path, kind, branch, origin,
  last activity). Asked at the first start (no: not asked again) and proposed again when older than
  `[ui] machine_days` (30), each time with what is read and stored, y / n; synced from the settings page, the palette
  or `xcluster machine sync` (`--rescan` at start: its question forced), its progress in a box in the middle of
  the screen (over any page, Esc hides it) (~5 s: the slow commands run in
  parallel). Local only; the global session reads it for a request about a local project, the user or the system;
- the answer of a sub-session it asked (`session_send`) **comes back to it** as a message `[reply from <name> (<id>)]`
  when the sub-session is done: no polling of `session_read` (each read costs a whole context);
  the text goes in `text` (`prompt` / `message` / `content` are taken too); a send with no text is refused, never sent as an
  empty `[from the global session]` prompt (`tests/session/send_prompt.sh` checks it with a fake `claude`);
  every end of a turn started for the global session calls it back **once**: the answer to the first prompt of a
  `session_spawn` (`reply: false` opts out), a later turn the agent starts by itself when a background task / Monitor
  completes (`[reply from ...]` with a note) - the agent idle, xcluster wakes it with the `<task-notification>` of its
  command done, or tells it a `[job ...]` / `[tasks]` result (origin `wake`, shown *woken*): that turn is one of its own, its
  result comes back too (before, the "waiting for my build" answer came back, the result after it never did; a reply whose
  background still runs says so: its result follows by itself, nothing to poll) -, an API error (`[error from ...]`, weekly limit...), an interrupted turn
  (`[interrupted: ...]`), an agent that exited; a task queued by the global session (`task_add`) is answered the same way
  (`tests/manager/callbacks.sh` checks it with a fake `claude`); the callbacks owed are saved with the state (an update or a crash of the
  core never loses one); a session closed before it answered: `[closed: ...]`, its agent stopped: `[stopped: ...]` (never left
  waiting); a task with a session of its own queued by a sub-session: its result (`[tasks]`) and the later woken turns of that
  session (`[reply from ...]`) go back to that sub-session; the system prompts say it plainly (the final message of each turn
  is the callback: the result in it, never nothing);
- **one-shot sessions**: `session_spawn` `one_shot: true` (set by the global session for ONE precise task, never for a project it
  will talk to again) closes the session to the trash (restorable) once its answer was relayed, when *Archive one-shot sessions*
  (`[sessions] archive_one_shot`, on by default) allows it - the flag is ignored when it is off. It stays when the user typed
  in it, shows it right now, it waits for a permission / question, another prompt is queued, or its turn failed / was interrupted;
- the task queue: a task whose target session does not exist (closed, never created) or whose dependency failed fails
  with its reason (`error` in `task_list`, told to the session that queued it); the finished tasks are archived after
  30 minutes (`task_list` `archived: true` lists them too; the Tasks session shows them under "archived"), and leave for good past the days of the trash or the last 1000;
- **notifications** (`[ui] notify`, `notify_global` / `notify_done` / `notify_permission` / `notify_sound`, `notify_app` for the Android app): the end of
  its answers, of the turns of the sub-sessions, a permission waiting; failsafe (no `notify-send`: nothing). See
  [The icon and the notifications](interface.md#the-icon-and-the-notifications);
- `/clear` and a new start (`n` at start) only start the context of claude again: the transcript stays, marked
  "new conversation" (the sub-sessions go to the trash as before);
- **several projects at once**: a request touching several projects is split, a task per project, sent as a group
  (`session_fanout`): their sessions (or their folders: created; a pattern `match` {under, has, name}: past 10 projects
  or sessions to create, the list is shown to the user first), a chain (`after`: a task gets the answer it builds on),
  a wait the global session chooses (`all`, `first`, `count`, `timeout_minutes` with what came, `stop_others`), a failed
  task tried once more; the global session is woken **once** with their answers and merges them (or a session of its
  own for a big merge: `merge: session`; `table`: a comparison table too); its progress card in the transcript of the
  global session, a notification at its end. The tasks go through the task queue: **parallel sessions**
  (`[sessions] max_parallel`: sub-sessions working at once) past which they wait in the **task queue** (`task_queue`:
  how many may wait, a new one past it refused), sent as soon as a place is free;
- **Start over** (the palette, Ctrl+K): every sub-session to the trash (restorable), the queued tasks and groups
  stopped, a new conversation for the global session - after a yes / no;
- **Wipe everything (sensitive)** (the palette, `wipe` typed to confirm; control `wipe`, never an agent's): start over
  with nothing kept - every session and the trash deleted for good; overwritten with zeros (synced) then removed: the
  session logs and archives, attachments, pictures, rewind backups, jobs logs, prompt history, drafts, stash, the
  conversations Claude Code kept of these sessions (`~/.claude/projects/*/<id>.jsonl` and folder, file-history, todos,
  session-env: never another conversation) and the memory of the global session (its own folder only); `core.log` /
  `debug.log` and the log of the global session zeroed and emptied (still written); their texts zeroed in the memory of
  the core, then given back to the system (`malloc_trim`). A link is removed, never what it points to. An interface
  still open keeps what it showed until it is closed; a copy-on-write file system (btrfs) may keep old blocks;
- it **stays**: its process ending by itself (not a stop) starts it again on its conversation (once a minute at most,
  told in the status line);
- between sessions, few tokens (like `rtk`): the results of the MCP tools are compact JSON without their empty fields,
  the answers of a sub-session to the global session (`[from the global session]`, a task of a group, `[questions from ...]`)
  terse `key: value` lines with quiet commands, the prompts of the global session the task only; what the user reads stays normal;
- the **MCP server** `xcluster mcp`: `session_list`, `session_status`, `session_spawn`, `session_send`,
  `session_allow`, `session_set_mode`, `session_set_context`, `session_interrupt` (`force: true`: as `/kill-session`, never on itself), `session_close`, `session_restore`, `session_trash`, `work_method`,
  `session_rename`, `session_cd`, `task_add`, `task_list`, `task_cancel`, `search`, `export`, `providers`,
  `session_wait` (until a session is done: its last answer only), `schedule_add` / `schedule_list` / `schedule_cancel`,
  `notify` (a desktop notification), `session_fanout` / `group_status` / `group_cancel` (below), and for
  the interface and itself: `ui_state`, `ui_focus` (show a sub-session while it goes on talking, `g` to come back),
  `ui_layout`, `ui_style`, `ui_panel`, `remote_control` (its own Remote Control), `settings_get` / `settings_set`
  (every option of the settings page), `cluster_info` (version, paths of its files, global session, agents and their
  commands, voice - speech model, models installed, what is missing -, service, interface: no search in its files),
  `config_files` / `config_read` / `config_write` (its own system prompt - it is
  started again on it after its turn -, the one of the sub-sessions, the vocabulary and the words of the voice,
  config.toml checked as TOML before it is written; the map of this computer read only), `machine_sync` (the question
  "Map this computer?" shown in the interface, the user answers it), `session_set_model`, `usage`, `session_display` / `session_display_update` / `session_display_get` (a rich display in a transcript,
  below), `session_pin` / `session_unpin` / `session_pin_get` (a message or a display pinned above the prompt), `external_conversations` / `session_import` (the
  conversations of the other agents of this computer, opened here), `session_transcript` (the entries of a transcript:
  `query`, `kinds`, `from` / `count`, `max_chars`), `session_context` (a context given to a session: another session, a
  conversation of an agent, a file; `summarize: true`: its gist), `summarize` (a small model reads a session, a file or a
  text, its gist comes back), `token_stats` (where the tokens go),
  `session_messages` / `session_edit` (the real conversation of a sub-session of Claude Code rewritten: texts replaced,
  messages deleted, its end cut) and `session_fork` - these two only when the user allowed them (`[sessions] global_edit`,
  `global_fork`, off by default), `web_access` (the web access:
  address, code, on / off, kick), `voice_engines` (the
  engines of the voice, local and free-tier APIs: languages, strengths, limits, free use, links, ready, used),
  allowed without asking (`--allowedTools mcp__xcluster`); every answer fits a budget taken from what is left of the
  caller's context (a tenth, 1.5k to 8k tokens): past it the biggest lists are shortened, the longest texts cut, and a
  second block tells what was cut and how to ask for less (`answer_tokens: N`, `full: true` for the whole);
  `session_list` gives each session in short (`detail: true`: every field); **code mode** (`[mcp] code_mode`, auto by
  default): `execute` runs one Python script calling the tools (`xc`, `call` on the custom servers, `pmap`), only what it
  prints comes back, `search_tools` finds them; on, only a few tools stay direct; auto learns it from a profile of its
  calls (on for heavy turns, off when the scripts save too little); a switch refreshes its tool list without a restart;
  bypassPermissions only; the custom servers through scripts too (`[mcp] code_external`) but `[mcp] direct_servers`;
  each custom server has a **route** - `internal` (xcluster's `execute`), `external` (the code-mode skill drives it: put
  in its `servers.json`, its `codemode` server given), `direct`, `auto` - decided by a profile's `mode:`, then
  `[mcp_sources] <name>`, then `[mcp] code_default`; the **profiles** of the code mode (notes per kind of server) listed,
  read and written by every session (`code_profile_list` / `_read` / `_write`); **Settings > Code mode** shows it all;
- **questions of the agents** (the tool `ask` of xcluster - no limit of 4, `[agent] questions` - or AskUserQuestion of Claude Code, asked even in `bypassPermissions`): a popup on the
  session shown, like Claude Code / Claude Desktop - the terminal: one question at a time, its options and their
  description, ↑↓ move the cursor only (it is never an answer), 1-9 pick; what is written on **Other** stays without Enter, in every interface: an arrow away, another question and back, the page drawn again (it is never an answer until it is validated, a multiple choice ticks it); one choice: Enter validates the option under the cursor and goes on; several choices: Enter / Space tick and untick (the answer follows the ticks; Enter on Other too, it never goes on), and a **Next →** row after Other (*Review →* /
*Submit →* on the last question, like Claude Code): ↓ reaches it, Enter or a click on it goes on with the ticks kept; ← / Shift+Tab the question before, → / Tab the next one (answered or not, like Claude Code: going to and fro never changes a validated answer - it shows again with its option marked ✔, only Enter on another option changes it - and the review flags the ones left; on the only question → / Tab sends it once answered), Other typed, Esc declines; the window / the web page: the same (a click on a radio validates it, check boxes tick, Enter ticks a box, Next only goes on); the voice: a bare "next" needs an option chosen first - Esc declines; the window: a dialog
  (radio buttons or check boxes, Other, Answer / Decline); its notice and notification tell the question; the global
  session sees them in `session_status` and answers with `session_allow` `answers` {question: label}; a plain allow
  is refused (the agent would go on without its answer). One question at a time for the whole cluster, shared by the
  keys, the mouse, the voice and the web page: the question of a sub-session is shown on the global session
  (`[sessions] questions_to_global`, on), its own view greyed (*waits for your answer: Ctrl+G*); the voice answers it
  (read aloud with its options when `speak` is on): a number or the label of an option chooses it, a word of `[send]` /
  `[next]` validates it (the next question; the last one: all sent), `[back]` the previous one, `[other] <answer>`
  types it, `[cancel]` declines (`voice-words.txt`). **The global session answers** the whole set for you: the key of the
  global session (Ctrl+G) in the terminal, *Global answers* in the window, the web page and the notification, or a word
  of `[global]` said (*la globale*, *laisse la globale répondre*, *let the global answer*): it chooses from the
  conversation, the project and `machine.md`, answers with `session_allow`, then tells you what it answered. The popup stays
  open meanwhile with its turn live (its step, its time, the tokens of its turn, its tools; the question bar too once put
  aside), still answerable by you, closed once it answered; its turn over without an answer: back to you, with its last words.
  **Review** (several questions, like Claude Code): after the last one, every answer on one page - *Submit* (Enter, 1)
  sends them, *Cancel* (Esc, 2) declines, ← goes back to edit the last one (the window: Answer opens the review, Back
  returns to the questions; the voice: *valide* submits). Taller than 3/5 of the screen, its answers scroll with Submit /
  Cancel in sight: ↑ / ↓, PgUp / PgDn, Home / End or the wheel over them (`▲ n line(s) above`, `▼ n more line(s)`), a
  pane that scrolls in the window and the web page.
  **Never locked**: the keys of xcluster pass through the popup (F9, Ctrl+T, Ctrl+N, Alt+G, Ctrl+K...; a click outside it
  in the terminal; the screen behind answers the mouse as without the popup: lit under it, its wheel, its right click
  menus), the question waiting and its popup back while its session is shown; **Later** (Alt+Q, a button in the
  window and the web page) puts it aside: a chip `? <name> asks` in the bar, Alt+Q or a click brings it back from any
  session. The dialog of the window is not modal.
  **Like the prompt** (terminal): Other and the chat are the editor of the prompt right in the popup: the completion of
  `@files`, `/skills`, `::sessions` (its list under the field), colours, long pastes and pictures of the clipboard (Ctrl+V)
  as blocks, Alt+Enter new lines, Ctrl+E the field in `$EDITOR`; the prompt typed before waits aside, back once the field
  is left. The answer gets the pasted texts whole and the pictures by their path.
  **Chat about this** (Alt+C in the terminal, a button in the window, a field in the web page): a chat about the
  questions inside the popup, with a small model (`[sessions] chat_model`: empty haiku for Anthropic, `session` the model of
  the session, `<provider>/<model>`, or a model alone: `sonnet`, `claude-sonnet-5-5` of Anthropic, another of the provider of the session), one call per message with the questions, where you are in the popup and what each question holds (answered, ticked, typed
  on Other, its notes, empty), the last messages of the session and of the chat as context, never the whole conversation; its own
  commands, never sent to its model nor to the session: `/clear` empties it, `/model [name]` shows or sets its model for this chat only
  (`/model default`: back to `chat_model`), `/help` (in the terminal `/` completes these, never the commands of the session): the conversation of the agent is never touched (no fork, no resume), the question stays
  open; its chat is shared by the interfaces and goes with the question once answered. In the terminal it has its own frame
  (*chat about this*), wrapped, within a height that keeps the popup inside the screen: the newest lines at the bottom,
  the older ones scrolled with PgUp / PgDn, Ctrl+↑ / ↓ (unless the preview of the option is taller than its pane: Ctrl+↑ / ↓
  then scroll that preview, like the wheel over it) or the wheel over it (`▲ n line(s) above`, `▼ n newer`). Its
  answers are short (6 lines at most, a system prompt of its own), a line `✻ thinking… 8s · ↓ 120 tokens` while one comes; asked to, it fills the answers (ticks, Other, the question or the review shown), never sends them, after an `Alt+Y` given once for these questions; for more room, **Alt+S** (a **Session** button in the
  window and the page) opens a whole session about the questions: the model of the session asking, the questions, its last
  messages and the chat in its first prompt, tables, code and pictures, no length; never a fork, the question waits.
  **A note on an option** (`n` on it, a `✎` button in the window and the page): shown under it, sent with its answer
  (`Red (note: ...)`), on a multi choice too.
  **Tell the session** (Alt+R, a button and a field in the window and the page; the tool `ask` of xcluster): your message
  goes to the session asking, in its own conversation; its call of `ask` returns it, the popup stays open, and the session
  rewrites, adds or removes questions in place (`ask` with `update`, `was`, `answer`: keep / adapt / reset, `reply`): an
  unchanged answer kept, a reworded one kept with a yellow `⚠` until checked, one of another meaning cleared; its turn shown live while it
  rewrites them (the session *working*: the popup, the question bar, its line under its transcript). `[sessions] global_answers` (off): the global session is told those
  questions and may choose their answer when it knows what you want;
- **the safety check of Claude Code** (a removal it cannot resolve, `rm -f $O/*.png`...): only a person may approve it.
  A sub-session in `bypassPermissions` asks for it: the global session decides (`[sessions] bypass_to_global`, on; it
  asks you when unsure), you can answer it too. In `auto` mode Claude Code denies it at once without asking: it is then
  shown to you as *safety check* (its reason under it); allowed, the session leaves `auto` for that turn, runs the same
  command again (allowed at once) and goes back to `auto`. The reason of every permission is shown with it;
- **the classifier of the `auto` mode giving no verdict** (a failure on its side, not a refusal): one short line counted
  (×N) instead of its long message each time; two in a row, the session goes to manual mode for the rest of the turn
  (its tools asked to you instead of failing again), then back to `auto`;
- autonomy (from its prompt): what the user asks explicitly is done without asking again; what it decides alone is
  proposed first;
- **Remote Control** (`remote on` / palette): the global session itself on claude.ai and the Claude app (the
  `remote_control` request of Claude Code on its own process): the same claude for both sides, live both ways - what
  is said on claude.ai appears here as it happens, a prompt typed here doesn't stop anything. Its link is shown in the
  header of the global session; it is on again at every start (and after `/clear`, `/model`, a rewind) until
  `remote off`. A background session of the old Remote Control (`claude --bg`) still holding the conversation is
  stopped at start (its conversation kept) and Remote Control goes on in the session itself. A prompt sent from
  claude.ai shows here like a typed one (and goes to the history): claude replays every prompt it gets
  (`--replay-user-messages`), the ones written here carry their own uuid and are not shown twice.

## The MCP page of the settings

`F9 > MCP` (the window: its MCP tab): every tool of the global session with what it does, each one on or off
(`[mcp_tools] <tool> = false`: refused at once with a message for the user, left out of its tool list at its next
start), and the custom MCP servers it gets too (`[mcp] servers`: `"name: command args"` for a local program, or
`"name: https://url"` for an HTTP one; written in its MCP config next to the one of xcluster at its next start).
`[mcp] shared` (protected, confirmed first, `off` by default) gives them to the sub-sessions of every agent too: `custom`
the custom servers, `all` those and xcluster's own server scoped to the session - Claude Code in its MCP config, codex by
`-c mcp_servers.<name>.*` (a local one through `xcluster mcp-run <name>`, its arguments off the command line of codex),
opencode by `OPENCODE_CONFIG_CONTENT`, qwen by its system settings file (`QWEN_CODE_SYSTEM_SETTINGS_PATH`). Test:
`tests/agent/shared_connectors.py`.

## What reaches who started a session

Its answers, questions, permissions and errors always do. The rest follows `[agent] report_rule`, per session with
`session_spawn` / `session_set_mode` / `/report`: `session` (default: the end of its background work and what it sends up),
`end`, `all` (every turn), `none`; `report_max` caps what a session may choose. A parent may also subscribe to the steps,
errors or ends of a child, and take the results of its xcluster jobs without waking it (`job_report`: `self`, `parent`,
`both`). A step of a wait stays in its session; `session_status` / `session_list` give the last kept text and its time.
Background work that died without waking its session is told once.

- `[agent] replies_wait` (off): an answer whose background still runs, with no question in it, is read with the next prompt
  of its reader instead of starting a turn.
- `[sessions] sleep_idle_minutes` (0: off, 60 at least): a session left alone that long stops its agent and resumes at its
  next prompt.

## Sub-globals (a lead per category)

`lead_spawn` (the global session; `category`, `reason`, optional `cwd` / `prompt` / `backend`) starts a **sub-global**: a
sub-session `lead-<category>` of that category that drives its sessions and reports to the global session (`report_status`,
its first answer sent back). One per category (asked again: the running one given back), `[global] max_leads` (3) at once;
`[global] leads`: `ask` (default: a popup with the category, its sessions and the reason; the answer told to the global
session), `auto`, `off` (refused). Both settings are protected.

Its tools (its own MCP server, whatever the `[agent] sub_*` settings): `session_list` (its category only), `session_status`,
`session_read`, `session_send`, `session_wait`, `session_interrupt`, `session_close`, `session_describe` (the category of a
session stays its own), `task_*` / `schedule_*` for the sessions of its category, `heavy_run` when the orchestrator is on,
and `lead_push`: `Bash(git push:*)` is taken away from its agent, the push is asked to the user each time (`git status -sb`
and the commits going out beside Allow), run on Allow (`GIT_TERMINAL_PROMPT=0`), its outcome told to it. Its system prompt
adds `templates/lead.md` (its category written in). `session_list` shows `lead` on it. Test: `tests/session/sub_global.py`;
`tests/agent/prompt_tools.py` checks that every tool, argument and setting the system prompts name exists for the session that
reads them.

## Session trees and policies (3.0.0)

Every session has a kind (`global`, `sub-global`, `sub-session`, `annex`) and a parent (`include/cluster/session/Tree.hpp`). A global and the
sessions under it form a tree; the lists, grids and graphs of every interface group by tree, the annexes at the bottom.
`[sessions] session_policy` (`parent-child` by default, up to `cross-tree`) and `annex_to_global` decide who may act on whom; one check
(`tree_allows`) serves the MCP tools and the CLI run in a session's shell; the user is never limited. `session_promote`,
`session_demote`, `session_reparent`, `session_split` and `session_request_split` (`xcluster tree ...`) change the places
(`src/cluster/manager/Manager-Tree.cpp`): at the end of the running turn, asked to the user unless `[agent] orchestration = "ultra"`.
Tests: `tests/session/session_tree.cpp` (`tree_tests`), `tests/session/session_tree_state.py`, `tests/session/session_policy.py`,
`tests/session/session_tree_change.py`, `tests/session/new_session_form.py`. Docs: the *Session trees and policies* page.

## Model and thinking policy

The global session runs on `[global] model` / `effort` (until you change them) and sets the **model and the thinking of
the sub-sessions** itself (`session_set_model`, `session_spawn`, `/model` and `/effort` sent to a session; the tool
`models_policy` gives it your rules). **Settings > Model policy** (`[policy]`, protected: it never changes them):

| Setting | What it does |
|---|---|
| Default model / thinking | what the sub-sessions start from (empty: none) |
| *How the default applies* | `free`: none, by the task · `advise`: the start, deviate for a reason · `force`: nothing else, anything else refused with the reason |
| Allowed models / thinking | the only ones it may choose (a name or a part: `haiku, sonnet`) |
| Ask before a costly choice | the **costly** models (`opus`, `fable`: by name or part) and efforts (`xhigh`, `max`, and above): a question on every interface (Allow / Deny, a notification) |

Its system prompt always carries a **routing guide** (from the binary, `templates/routing.md`): cheap model and low
thinking for lookups and mechanical work, balanced for ordinary coding, premium and high thinking only for hard problems;
start low and escalate on a real failure; never move a large session to a stronger model for one step (its whole context
is re-read at the new price) but open a new sub-session with a short brief, so no context is duplicated, one per sub-task
that needs another model. The tool `models_policy` gives it your rules live: the models of its provider with their tier,
price, whether they are costly / allowed and **what a turn of each really cost you**, the efforts ordered by cost, and the
spending against your limits.

A costly choice returns at once to the global session (`asked`): the session keeps its model (a new sub-session starts
on the default) until you answer; Allow applies it (the conversation goes on) and tells the global session, Deny keeps it
and tells it why. These questions are yours alone: the global session cannot answer them (`session_allow`, the ask
commands). A change you make yourself (palette, `/model`, `xcluster model`) is never gated.

## A team of providers, a cross review

Two more rows of **Settings > Model policy**, both **off by default** (protected like the rest of `[policy]`):

| Setting | What it does |
|---|---|
| `team` / `roles` | the global session splits a task by role and starts each part with `session_spawn` `role` (no backend: the one of its role); `roles` = `role=<provider>[/<model>]`: `plan=anthropic/opus`, `code=codex`, `review=anthropic/sonnet`, `cheap=ollama/qwen3` |
| `cross_review` | `off` · `on_demand` (the tool `review_request`) · `auto` (also after each turn that changed the git repository of a session) |
| `review_with` | the reviewer `<provider>[/<model>]`; empty: the `review` role, else another provider than the session's |

`review_request` (`session`, `focus`, `backend`; the global session and the user for any session, a sub-global for its
category, a sub-session for its own changes) queues a one-shot task: a session `review-<name>` (role `review`) in the same
folder reads `git status`, `git diff HEAD` and the last commits, edits nothing and lists the real problems with `file:line`;
its answer goes to the session reviewed as `[review by <backend> of your changes]`, which checks and fixes. `auto` keeps the
state of each repository (commit, changed files, their content) at the start and at each turn end; never reviewed: the
global session, a sub-global, a reviewer, a failed turn, the turn after a review (no loop). The role of a session shows as
a muted badge (`code·codex`) beside its category in every interface. Test: `tests/manager/team_review.py`.

## Image generation

**Settings > Images** (`[images]`, protected, **off by default**): the MCP tool `image_generate` (the global session, a
sub-global, the sub-sessions of every agent) makes an image with `provider` - `openai` (`gpt-image-1`), `google` (Imagen,
Gemini), `xai`, `stability`, `replicate`, `fal`, `bfl` (FLUX): an API key each (`xcluster auth login <provider>`), or a
local `comfyui` (its first checkpoint, or a `workflow` of yours in the API format) / `ollama` (`x/z-image-turbo`). `ask`
(default): each image asked to the user with its prompt, its path told back as a `[reply]`; off: made during the call
(`view: true` shows it to the agent). `out` a file in the folder of the session only, else `dir` (default
`~/.local/share/xcluster/images`); `max_per_day` (20) counts the images of `images/log.jsonl`. The key goes to the script
(`image-generate.py`, Python standard library) in its environment, never on a command line. Test: `tests/desktop/images.py`.

## Work method

**Settings > Agent > Work method** (`[agent] work_method`, `work_method_text`; protected: the global session never changes
them): how you like the work organised - a **preset** plus your own **free text**:

| Preset | Meaning |
|---|---|
| `free` | no method (default) |
| `list-review` | a task list, then a review, repeated until good: the global session splits a request into a numbered list (or a `session_fanout`), asks a session for a review of the result, sends the defects back as a new list, until a review finds nothing |
| `one-task` | one task at a time: one task per prompt, its answer awaited before the next |
| `plan-first` | a plan first (no edits), shown to you, then the go-ahead |
| `plan-verify` | a plan validated by you first (large work only), every task, then ONE global check of the whole (build, tests, style, audits together), its problems fixed, the check again - passes until one finds nothing |
| `tasks-verify` | the same without the plan: every task at once, then the global check passes until clean |
| `custom` | only your text |

The method is injected, short (a paragraph), in the system prompt addition of the sub-sessions and in the routing guidance
of the global session (taken by each session at its next start; the global session splits what it dispatches
accordingly). `work_method` (MCP) lets the global session read it.

**Detection** (`work_method_detect`, default off; `work_method_every`, default 20): the global session may *propose* a
method from how you phrase requests. Its tool gives it a **small sample** read from the transcripts without any model
call (counts of prompts with task lists, asking a review, asking a plan, one-liners, and ~10 of your recent prompts, 220
characters each), only when the detection is on, once per N sessions it started (`session_spawn` then tells
`work_method_due`) or when you ask. A proposal (`work_method` `propose`) is a question on every interface (a popup:
**Allow** / **Deny**, a notification); only Allow writes the setting, Deny is final for that proposal and is told to the
global session. Never applied silently. State: `method.json` in the data folder (counter, the proposal waiting).

## Orchestration mode and background jobs

`[agent] orchestration` (Settings > Agent) tells the global session how readily to split work: `compact` (the fewest tokens: several
tasks of a project go in ONE session, it asks you before splitting), `hybrid` (default: several sub-sessions when they pay)
or `ultra` (a sub-session per task); work across several sessions goes in one `session_fanout`. Both system prompts also say
to prefer ONE call or ONE background task read once at the end over many wake-ups that each reload the context.
`[agent] delegate_reminder` (`both` by default, `prompt`, `work`, `off`) reminds it, hidden, to send the work of a project to
its sub-session: with each of your prompts, and once a turn when it starts doing that work itself.

`[agent] workflow` (Settings > Agent > *Workflows of the model*, right under it, off by default) decides about the multi-agent workflows of the model
itself when it has them (Claude Code: its `Workflow` tool, ultracode; dozens of agents, a lot of tokens). Off: never, the tool taken away from it
(`--disallowedTools Workflow`) and said in its system prompt. On: allowed and asked, it uses them on a big task without asking. For the sessions
started from then on (a protected setting: the global session never changes it).

A heavy job is opened like an agent or a shell: a click (or Enter) on it in the **Tasks** session shows its command, session, folder, pid,
memory in use, threads, priority, its time live and the end of its output (read again every second), with its actions (stop / resume,
priority, kill with a reason, its session) - terminal, window, web page and app.

`/jobs` (palette: *Background jobs*) lists everything that runs without a prompt - the `!commands` (`b1`), the heavy jobs (`j1`),
the tasks (`t1`), the agents and shells the sessions made themselves (by their task id, foreground or background) and the working
sessions - and `/kill <id>` stops one (`/kill all`: the `!commands`).

The global session always exists: if it is missing (a restore waiting, a failed start) the core starts it again, and a live update
first starts the new binary in isolation - if it does not run, the update is cancelled and nothing is stopped. The previous sessions
are asked at every start by default (`[ui] restore = "ask"`: r restore, n new, q quit). In the terminal, Shift+Enter (or Alt+Enter) is a new line;
text values of the settings suggest models, providers, folders and programs (Tab takes the first, arrows choose).
