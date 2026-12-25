# Prompt

Like Claude Code: **`@`** completes the files and folders of the project of the session (the global session, whose
folder is its own: of the folder xcluster was started in, inserted as `~/...` paths), **`/`** the local commands,
the skills and the commands of the agent, then their arguments (`/cd` and `/new` folders, `/mode` modes, `/restore`
closed sessions). In the list: **Tab** completes without validating (into a folder: its content), **Enter** accepts
and closes, **↑ ↓** choose, **Space** / **Esc** close it (`\ ` + Space: a space inside a name).

**Modes of the prompt** (the terminal, the window, the web page; its sign and its target show it: `$ shell in <folder>`, `: command`):

| Prompt | What it does |
|---|---|
| `!<command>` | run by your shell (`$SHELL -c`) in the folder of the session, like `!` in Claude Code: the command and its output go in the conversation; given to the agent with your next prompt (not shown in it)? asked after it ran: **this time**, **always**, **not this time**, **never** (the palette, a list in the web page, `:share yes/no/always/never`); always / never are written in `[ui] shell_context = ask / always / never` (Settings > Interface: asked again); no session: its output is told. The web page and the app: refused unless `[web] shell = true`. Completion: the commands of your real shell (its aliases, functions, builtins, programs: read once from `zsh -i` / `bash -i`), then files; a command that lasts more than 8 s goes **to the background** (a shell `b1`: `/shells` lists them with their last lines, `/kill <id|all>` stops one and everything it started, its output comes in the conversation when it ends, a notice tells it); a **program that needs a terminal** (vim, nano, less, man, top, htop, ssh, a REPL, an interactive container...) is never run without one: the terminal interface hands it its terminal and takes it back when it quits (exit code told), the window opens a terminal emulator in the folder, the page says to use a terminal; Ctrl+K *Background shells* |
| `:s/old/new/[g][i]` | your last prompt of the conversation changed (a regex of 512 characters and 64 levels of parentheses at most, its search bounded; any delimiter, `:%s` = every match), back in the prompt to send |
| `:r <file>` / `:r !<command>` | the file / the output of the command in the prompt |
| `:w [file]` · `:e <folder>` · `:q` · `:qa` | export the conversation (Markdown) · the session in another folder · close the session · quit xcluster |
| `:set <key>=<value>` | a setting (`ui.notify=false`, `layout=grid`; completed with their current value) |
| `:g/<text>/` | search the conversation |
| `:new` `:model` `:mode` `:effort` `:clear`... | the `/command` of the same name; `:help`: the list |

**Matching of the lists** (`[ui] matching`, Settings > Interface): the completions (`/`, `@`, `!`, `:`, `:set`, the
models, modes, efforts, the trash), the paths and the palette use **c2dmp-hsm** of libutils (`c2dmp`, the default): a
typo, a missing, doubled or swapped letter still finds it (`/modle` → model, `@redme` → README.md, `!gti` → git),
the closest first; the palette matches each word typed against the words of its actions (`mode:` / `share:`... keep
their kind). `raw`: what starts with the text typed, then what contains it.

**Prompts coloured by their origin** (`[ui] prompt_origin`, Settings > Interface; terminal, window, web page and app): in
a transcript, a prompt is coloured by where it came from, with a label in its header (never by colour alone): **you**
(the accent of the style, as before, no label), **`mcp`** (the global session or the cluster: `session_send` /
`session_spawn`, `[reply from ...]` / `[error from ...]` / `[interrupted ...]` callbacks, group answers, `[form ...]`
answers, forwarded permission / question answers; violet `#8a3fb5` light / `#bb8cf2` dark) and **`task`** /
**`scheduled`** (the task queue, the jobs of the orchestrator, the schedules and reminders; one colour, magenta
`#b3267a` light / `#f08ccb` dark, two labels). The default colours keep 4.5:1 or more on the built-in styles and stay
apart from the accent (blue), `ok` / `warn` / `error` and the grey of the marks. Own colours: `prompt_color_user` /
`prompt_color_mcp` / `prompt_color_task` (`"#rrggbb"`, empty = the default); `prompt_origin = false`: all as before. The
origin is stored with the entry of the transcript (`origin` in its log, kept after a restart, shown by every
interface); an old transcript is read from the markers of its text (`[from the global session]`, `[reply from`,
`[scheduled w`, `[tasks]`).

**The special parts of a prompt sent** stay a little apart in the transcript (terminal, window, web page): the `/skills`
and `/commands` that exist, the `@files`, `::sessions`, `[Image ...]` and `[Pasted text ...]` in a shade of its colour,
underlined (dotted on the page); what was pasted in a shade of its colour only. Where the pastes are is kept with the
entry (its `tool` field: `paste:a-b,c-d`, bytes of its text), so it stays after a restart.

**A prompt sent stays as it was written** (terminal, window, web page): its pictures are `[Image #N]` (the entry keeps
`[Image: <path>]`), a paste longer than `paste_lines` / `paste_chars` is its `[Pasted text #N +L lines]` (a shorter one
stays inline). The mouse on one previews it (the picture, the first lines of the text), a click opens it (the picture in
`[ui] image_viewer` or a new tab of the page, the whole text in a popup with `Copy` in the window and on the page).

**`[I` / `[T` typed by hand** (terminal, window): a list of the pictures (those of the prompts sent, the 8 newest of the
pictures folder - `XDG_PICTURES_DIR`, `~/Pictures`, `~/Images` - and of its screenshots folders) and of the texts pasted
in the prompts sent, the newest first; the one chosen becomes its `[Image #N]` / `[Pasted text #N]` block, nothing
chosen leaves the text as typed (a label typed whole is never an attachment).

**The terminal stays in the foreground**: Ctrl+Z never sends it to the background (in the prompt: undo; at a question of
the start: quit, asked again next time) and a stop signal is ignored; started with `&` it is refused (in `auto`, the
window opens instead when there is a display). In the background: `xcluster --gui &` or `xcluster serve &`.

| Key | Action |
|---|---|
| Enter | send (a local `/command` runs in xcluster, any other `/command` goes to the agent); while a turn runs the prompt is **queued** (shown under the transcript); the prompt leaves at once ("sent", "/clear…"): the send and the commands run in the background in their order, an error puts the prompt back |
| Alt+Enter / Shift+Enter | new line (prompt on several lines) |
| Esc | the last queued prompt of the session back in the prompt, removed from the queue (to edit it; one already given to claude stays) |
| Ctrl+↑ / Ctrl+↓ (or the wheel over them) | the side panels scrolled when they overflow (`▲ n above`, `▼ n more`) |
| F8 / `/now` / a click on the first queued line | the next queued prompt sent now: the running turn interrupted (the window: the palette; the web page: *Send the next now*; the control: `send_next`) |
| | **Queued prompts** of a Claude Code session are taken in the running turn, like the queue of Claude Code (`[sessions] queue_given`): kept in xcluster while the agent only writes - editable, cancelled (Esc, ↑ back in the prompt) or sent now (F8: the turn interrupted) -, given to claude as soon as one of its tools runs (0.8 s after they are typed at the soonest, a tool starting gives them at once), taken at its next step (the request after that tool) - `auto` (the default): every one waiting at once when they go together (from the same one, 2000 characters at most, its context under 70 %, no compaction running), else one a step; `one`: one a step, the next given once claude took the previous one; `step`: every one at once -, shown `↳ given` and no longer taken back, out of the queue once claude's transcript says it took them (a quit or an update stopping the turn sends again only the ones it had not taken yet, never twice); a turn without a tool: sent at its end as the next turn. `end`: always held until the end of the turn |
| Esc / Ctrl+C with voice prompts waiting | drop the last one / all of them (before anything else these keys do) |
| Esc (`[keys] take_back`) | one rule, by what is going on: a **queued** prompt goes back to the editor (removed from the queue); a turn **running** (or waiting for a permission): **Esc Esc** (the first Esc says so) interrupts it and only that prompt is taken back - it leaves the conversation (claude goes on from the message before it, `--resume-session-at`) and its text returns to the editor to be edited and sent again (`prompt taken back`); **nothing running and an empty prompt**: the chooser of the points of the conversation (below); **nothing running and a prompt being written**: Esc Esc clears it (the first Esc says so) |
| Esc, the rewind chooser | the prompts of the conversation, newest first, each with its time, its first line and the size of its answer / its tool calls; ↑ / ↓ choose, Enter goes back to just before the prompt chosen (the prompt returns to the editor; the later messages leave the conversation the agent resumes from), the `Cancel` row or Esc changes nothing; the line under the list shows what will be dropped (n messages, prompts, tool calls). Never while a turn runs. What it removed is kept in `rewind/<session>-<time>.json` of the data folder (the old leaf of claude, the removed lines of the log: claude's own transcript is never touched, so the old conversation is still there to resume at that leaf) and, with `[ui] stash_rewound = true` (off), the dropped prompts go to the stash. `/rewind` opens it too |
| ↑ / ↓ | a **visual row** of the prompt: a prompt wrapped over several screen rows (even without a real line break) moves up / down by row, keeping the column as near as possible (a remembered target column, cells: wide characters and emoji count 2, a pasted-text / image chip is one block, the wrapping follows the width of the box: grid cell or list); on the **first / last** visual row (or empty): ↑ first takes back a prompt waiting in the queue (out of it), the one being written stashed first (the window too) - a prompt already given to the agent is never taken back by ↑ (Esc Esc only) -, else the history of the prompts of the session shown, never looped; the prompt being written and the entries changed are kept while browsing (forgotten when a prompt is sent), each with its own images and pasted texts only (its chips: those of the prompts browsed before never stay); every way to empty the prompt (send, Esc Esc, Ctrl+C, stash...) starts the browsing again from the newest. The web page and the app: ↑ in the empty prompt takes back the prompt queued last (only a queued one), Esc Esc a running turn, no history there |
| Ctrl+E | edit the prompt in an editor: `[ui] editor`, else the first installed of nvim, vim, vi, `$VISUAL`, `$EDITOR`, emacs -nw, nano (window: a multi-line dialog); the pasted texts are there in full, the ones left unchanged are blocks again after |
| Ctrl+Z / Ctrl+Y | undo / redo |
| Ctrl+A, Shift+← →, Ctrl+Shift+← →, Shift+Home / End | select all, by character, by word |
| Ctrl+← → , Home / End | move by word, to the start / end; a line break is a stop: at the end of a line the start of the next one, at its start the end of the one before (never into the first / last word of the other line; Ctrl+Shift selects the same way) |
| Ctrl+X / Ctrl+C / Ctrl+V | cut / copy (with a selection) / paste: text, or an **image** of the clipboard as `[Image #N]` |
| Backspace / Delete / ← → on `[Image #N]`, `[Pasted text #N]` | the whole block at once (one character for the editor, like Claude Code) |
| Ctrl+S / Ctrl+P | stash the prompt (and clear the editor) / take the last stashed one back (kept over the runs; full: see `stash_full`) |
| Ctrl+L (`[keys] stashes`) | the **stash list** (the style of the history popup): newest first, time, first line, the session it was written in, loaded into the session in focus. Enter loads the one chosen and **removes it from the stash** (when the prompt is not empty: Replace - the one being written goes to the stash -, Append or Cancel); Del / x removes one (no confirmation, `u` undoes it); `X` (or Shift+Del) clears all in **two steps**: a question `Clear N stashed prompts?` with `No` chosen, `y` (or a click) chooses `Yes`, Enter (or a second click) does it, Esc cancels. Ctrl+L was free (no redraw key to move) |
| Ctrl+R | history of the prompts sent to the session shown (type to filter, Enter puts it in the prompt; Tab: every session) |

Local commands: `/pwd` (where the session runs: its folder, the computer, its pid - shown only, nothing sent), `/cd <folder>`, `/new <folder> [backend]`, `/mode <mode>`, `/rename <name>`, `/category <word>`, `/tags a b` (`+a` / `-a`), `/group`, `/close`, `/interrupt`, `/kill-session [session]` (the agent stopped by force, the session kept; `/kill` stops one background command),
`/export [file]`, `/restore [session]`, `/clear` (a new conversation: the transcript emptied, archived in `logs/archive/` for `search`), `/model <name>` (same
conversation, another model), `/cost`, `/context` (a popup, below), `/rewind` (= Esc Esc on an empty prompt), `/exit` (= `/close`),
`/settings`, `/vim`, `/help`; the header of the session in focus shows how it runs: its provider / model, **api** (an API key, billed per
token) | **auth** (a login, a subscription) | **local**, its thinking (`think high`) and its mode (terminal, window, web page, app); the commands that only show something are answered here, in a popup, never asked to the
agent (nothing in its conversation, nothing spent): `/usage` (the 5 h / 7 d windows of the account with their reset, then a table by scope, the first
four inside each other - this session (named), this run of xcluster (every session of this instance since its core started,
since when), this instance (every run of it: its `●` line below), xcluster over every instance of the computer, then each
window, today, 7 days, lifetime (closed or archived sessions, Claude Code outside xcluster and what was spent from
another computer, as a % only, have their own rows: the rows add up to the total) -
with its tokens (the cache read included), the ones the limits count (priced as input: cache read x0.1, cache written
x1.25 / x2, output x5), its estimated cost and its share of each window (its counted tokens among every use of the window
on this computer, Claude Code outside xcluster included); then a compact table **by instance** (the main one and the
independent ones, stopped ones too, each from its own ledger, this one marked `●`: today, 7 days, lifetime, cost, share
of each window; a **total** of the columns under a rule; more instances than the popup holds: only the rows between the
header and the total scroll - ↑ / ↓, PgUp / PgDn, Home / End, the wheel; terminal, the rows out of sight told `▲ n` /
`▼ n`; web page: past 12 rows -, both always in sight); the popup scrolls with the arrows, PgUp / PgDn and the wheel; the MCP tool `usage` gives the same
`scopes`, with `instances`), `/context` (the session in focus: a gauge of its context - used / window, the auto-compact,
the free room, the model -, what fills it as Claude Code tells it - each part with its tokens and its share, the room
kept for the auto-compact, the deferred parts apart -, its messages by kind, the tokens and cost of its last turn, the
running one and since its start; `/context all`, or Tab in the terminal, a button in the window and the web page: every
session of this instance - the global one first, its sub-sessions after - with its state, a gauge of its context, its
tokens, cost and turns, their sum and the fullest one; `/context <id>`: another session), `/tokens` (where the tokens go: by kind, origin of the turn, part of the
context, tool, the hot spots; `/tokens all`, `/tokens origin,tools`, `/tokens export pdf|md|html|json|rtk [file]`), `/info` (= `/status`, and Ctrl+K *Session info*: everything about the session in focus - agent, model, thinking, api / login, mode, folder, conversation, tokens, context, cost, the limits and the budget, the account windows), `/skills` (the skills of the user and of the
project, the plugins of Claude Code), `/mcp`, `/plugins` (the browser below). These popups are styled in every interface: a title, tables in a
frame with round corners (a header row on its rule, the numbers lined up to the right), notes, bullets and keys coloured, a gauge for each window
of `/usage` and each context of `/context` coloured by its level (green, orange past 60%, red past 85%), the shares of `/context` in the accent; the terminal sizes the popup to its text and scrolls a long one (↑↓, PgUp / PgDn, Home / End, the wheel), the window opens it at its
size within the screen. The commands of the agent (`/compact`,
skills...) are completed too. `::` completes the sessions (open ones with their state and folder, then the closed
ones) to point at one in a prompt (`ask ::backend to run its tests`; the agents are told what `::name` means). In the
prompt, a `/command` at its start, the `@files` and the `::sessions` are drawn in the accent colour on the surface,
like the pasted images and texts. A pasted image goes to Claude as an image block (to the
other agents as `@path`). The images are saved by content (`img-<hash>.png`): the same image pasted again (or its chip
clicked) is one more reference to the same `[Image #N]` ("here, here and here"), the image itself is sent once; the
images are numbered in the order of the text when sent.

**The Tasks session** (`☰ Tasks`, first in the list; `/tasks`, the palette *Tasks*, the window's *Tasks*
button - in the grid: a window of its own; next / previous session and Ctrl+B + an arrow go through it, before the
global session): what the sessions do and what waits, in place of a conversation. It has no prompt (its rows are
clicked, the palette, the global session or `xcluster task add` / `schedule add` make new ones).
- **Todo lists**: the list of each session (like claude.ai: ☒ done, ◼ in progress, ☐ to do; its TodoWrite /
  TaskCreate / TaskUpdate - `claude -p` gets its todo tools: `CLAUDE_CODE_ENABLE_TODO_TOOLS`); a session's own: its
  right panel *tasks*.
- **Task queue**: running, waiting, done, failed, cancelled (the first ones, `… +n more`), who made each (you, the
  global session, a session), where it goes, since when, why it was cancelled.
- **Scheduled**: the reminders and prompts at a time (`schedule_add`), waiting by their time, then the ones run (kept,
  counted) or cancelled.
- **A click on one: its actions** - start now (past the limit of parallel sessions) / run now, cancel or delete
  (a reason asked: told to the session that made it), archive (the archive: *▸ N archived*), open its session.
- **Without the mouse**: ↑↓ / `j` `k` choose a row (lit `▌`, kept in sight), PgUp / PgDn, Home / End (`g` / `G`),
  Tab / Shift+Tab the next / previous part, Enter / → / Space its actions (a todo list: its session); the window:
  ↑↓ / Tab between its links, Enter; the web page: Tab or ↑↓ / `j` `k` between its rows, Enter / Space. With no
  session yet, the Tasks session is still shown (its queue, its schedules).
- A session closed: its waiting tasks and schedules cancelled ("its session was closed"); deleted for good: removed.
- The control: `task_act` / `schedule_act` (cancel, delete, archive, unarchive, force / trigger, a reason), `todos`;
  the MCP: `task_act` (the global session).

**Tasks and schedules in depth** (MCP `task_add` / `schedule_add` and the others; every argument is optional and backward
compatible; the same from the CLI, the palette, the Tasks session):

| `task_add` option | What it does |
|---|---|
| `after`, `after_sessions` | wait for tasks to be done / for sessions to be idle (nothing queued for them) |
| `on_event` | `{type: session_idle (session) \| git_push (repo, branch: a new commit on the remote) \| command \| file (path, changed)}`, looked at in a background thread (file 5 s, git 60 s); **command**: `command`, met when it exits 0 (or `code: N`) and its output is the one asked (`stdout` exactly, `contains`, `regex`), run `every` N seconds (default 30, `"constantly"` = 2 s), `fail_after: N`: N failures in a row (it could not run, or it exited with another code than 0 when no `code` is asked) and the task fails with the reason, its owner told (1 = at the first, 0 = never) |
| `spawn` | `{cwd, name, backend, mode, effort, profile, one_shot}`: the task makes its own session (the policy of the user applies; `one_shot`: closed to the trash after it) instead of looking for a free one |
| `priority`, `max_concurrency` + `lane` | higher first; at most N tasks of a lane running |
| `timeout_minutes`, `retry` + `retry_delay_minutes`, `max_cost`, `max_tokens` | stopped and reported when exceeded (its author is told why), tried again after an error, a budget measured on its session from its start |
| `expect`, `notify`, `reply` | `compact` (a short answer asked) or a file path (the result is the file); a notification at its end (setting *Each task done* turns it on for all); `reply: false`: its author is not told |
| result | the answer is kept in the task (`result`, `[sessions] task_result_chars`); `{{t3.result}}` (also `.status`, `.error`) in a prompt is replaced by that of t3, which then runs first |

`task_act`: cancel, delete, archive, `retry`, `set` (priority, timeout, retry, budget), `force`.

| `schedule_add` option | What it does |
|---|---|
| `when` / `every` / `cron` / `reset` | once (`+30m`, `HH:MM`, `YYYY-MM-DD HH:MM` in `tz`), every N minutes, a cron expression (`*/15 9-17 * * mon-fri`), or at each reset of the `5h` / `7d` limit window |
| `days`, `window`, `quiet`, `tz` | only on these days (`mon-fri`, `weekend`), inside / never inside these hours (`09:00-18:00`, `22:00-07:00`), in this timezone (IANA name) |
| `until`, `max_runs` | ended after a time / a number of runs |
| `if` | `{session_idle, command (exits 0, or the `code` / `stdout` / `contains` / `regex` asked; `fail_after`: N failures in a row and the schedule is cancelled), file_changed, usage: "5h>80" \| "7d<30"}`: not met, that run is skipped (a one-time schedule looks again every 5 min) |
| `action` | `prompt` (default), `notify`, `spawn` (`options.cwd`), `task` (`options`: the task options above), `command` (`options.command`, run locally, **no model**, only a non-empty output is sent to `session` or notified with `options.output: notify`) |
| `ack`, `nag` | asked again every `nag` minutes (12 times at most) until `schedule_act` `ack` |
| `dry_run` | nothing made: when it would fire |

`schedule_list` gives the next times, the rules, the runs, the skipped ones, the last runs (history) and the note of the last
pass; `schedule_edit` changes any field (`pause: true` / `false`); `schedule_act`: pause, resume, snooze (`minutes`),
ack, trigger (run now, conditions skipped), cancel, delete, archive. The Tasks session shows the same everywhere (terminal,
window, web page) with the actions of a row: run now, pause / resume, snooze, change the time / text / repeat / cron, cancel.

**Sub-sessions** (claude driver) get their own small MCP (`task_add`, `task_list`, `task_cancel`, `task_act`,
`schedule_*`), scoped: they see and manage only the tasks and schedules they made; a task of a
sub-session runs for itself after its turn and its result comes back to it as `[tasks] ...`; a schedule wakes itself only;
a local command (action `command`, `if.command`, `on_event: command`) and `force` are never theirs. The settings
(`[agent]`): `sub_read` (on), `sub_tasks` (on), `sub_schedules` (off), `sub_spawn` (off: tasks / schedules that start
sessions), `sub_spawn_cap` (2: the sessions of its tasks a sub-session may have waiting or open at once); the global
session always manages everything. A session takes the change at its next start.

**Sessions by hand**:
- **A new session on a project**: `/new <name>`, `/cd <name>`, the palette *New session on a project*, the web page,
  `xcluster spawn <name>` and the global session (`session_spawn`) take a folder or the name of a project of the
  map of this computer (its git repositories, `machine.md`): the closest by its name (a typo found: c2dmp-hsm), its
  path / kind / origin far behind. The folders are completed with the projects first (`/cd alph` → alpha-engine).
- **A right click on a session** (the list; a long press in the web page): its menu - open, rename,
  describe, move to another folder, open its folder / a terminal there, **archive** (closed, to the trash, restorable)
  and **delete for good** (asked first: yes / no; its conversation gone, not in the trash).
- **In the session**: `/close` (archived), `/delete` (asked first), `/delete!` (at once, no question). The global
  session: `session_close`, then `session_purge` for good (only when you asked).

**Chips** above the prompt, one per image / pasted text of the prompt (dim when removed from the text): mouse over shows
the image (terminal: its pixels as half blocks through `magick`, or the symbols of `chafa` with `[ui] image_preview =
"chafa"`; window: the image itself) or
the pasted text; **click** puts it back in the prompt; **right click** opens the image in the viewer of the desktop
(`[ui] image_viewer`, default `xdg-open`: the real image, outside of the terminal).

**Paths in the transcript**: a path that exists in the line of a tool or in its result (`Read(/tmp/x.png)`,
`picture([Image: /…/g-1.png])`, `/home/…`, `~/…`) is underlined; a click opens it (a picture in `[ui] image_viewer`,
anything else with `xdg-open`), the mouse on a picture shows it (terminal: in a corner of the transcript, away from the
mouse; window: a tooltip). The web page links only the pictures: `/api/picture` sends one when the entry of the session
holds its path, a real picture, never a hidden file (except the pictures of xcluster's own folder).

**History and stash** keep the images and the pasted texts of a prompt: one taken back (↑, Ctrl+R, Ctrl+P) has its
`[Image #N]` and its `[Pasted text #N]` blocks again.

**The stash** (Ctrl+S, list Ctrl+L, Ctrl+P: the last one back) is **global**: one list in `stash.json` of the data folder (atomic
write, over the restarts, even if never unstashed), each prompt with its time and the session it was written in, loaded into
whichever session is in focus. At most `[ui] stash_max` prompts (10, settings page > UI); when it is full, Ctrl+S
**refuses** and the prompt stays in the editor (nothing is lost) - `[ui] stash_full = "drop_oldest"` makes the oldest one
room instead, with a notice. The copies xcluster makes by itself (a prompt replaced by a queued one, a history entry, a
rewind) are never refused, so the list may pass the maximum until you clean it. Limits: 256 KB a prompt, 4 MB in all.

**Limits of the account** (panel *Cost*, `/usage`, the stats): each window with what is left before its reset: `5h limit (4h40m)  13%`, `7d limit (3d5h)  21%`, `(40m12s)` under an hour; none when it is not known.

**Pasted text**: a paste of more than `[ui] paste_lines` lines (3) or `paste_chars` characters (800) is one
`[Pasted text #N +L lines]` block in the prompt (0: never); it is sent, stashed, edited (Ctrl+E) as its full text. In
the terminal the paste of the terminal itself (Ctrl+Shift+V, bracketed paste) arrives in one piece: its new lines don't
send the prompt. **What is pasted is told to the agent**: every paste (a block or a short text; the terminal, the window,
the web page) carries two invisible marks in the prompt, and the agent gets it between `<pasted>` and `</pasted>` - you see
the plain text in the prompt, the transcript and the history. A command pasted at the start of an empty prompt (`!`, `/`, `:`)
keeps its mode, without marks, seen as it is; a **block is never run**, whatever its first line (a text copied from a page: `!curl ... | sh` under its
`[Pasted text]`): it goes to the agent as text (`!` typed first, then the block: run).

**A big paste takes time: its popup tells where it is.** A terminal gives a paste character by character, and Ctrl+V reads the clipboard
(`wl-paste`) in the background: past 0.4 s the popup *Importing...* shows its size so far, its steps (reading, preparing the image, storing it)
and the screen goes on. A text over 64 MB is cut, and told. A paste is **never keys**: taken first of all, its letters are not the keys of a popup
over the screen (an update offered, the core lost); with a popup of keys open (a device asking to connect, the map of this computer...) it is
refused with a note, never its answer; an end of paste that never comes (nothing of it for 10 s): what came is kept, the keys are keys again. The
terminal of the page removes the escapes of what it pastes, like a real terminal.

**Unsent prompt**: what is typed and not sent is kept - saved a moment after each change and at the quit
(`drafts.json` of the data folder, one per interface: the terminal, the window; the web page and the app keep theirs in their
browser), given back at the next start ("your unsent prompt is back"), even after a crash or a power loss; a prompt sent
or cleared removes it. The **stash** (prompts put aside) is saved the same way (`stash.json`, kept over a quit / crash) and tied
to its session like the history: its list shows the prompts of the session first (the others with the name of their session),
taking one back takes the newest of the session first. A prompt taller than its box scrolls with **one line kept above and below the cursor** when there is
one (the cursor is never on the edge line with text beyond it).

**Vim mode** (`/vim`, the palette, or `[ui] vim = true`): the prompt starts in Insert (`-- INSERT --`), **Esc** goes to
Normal (block cursor, `-- NORMAL --`): `h j k l` / arrows, `w b e`, `0 ^ $`, `gg G`, `f t F T<c>`, `x X s S D C`,
`dd cc yy`, `d c y` + a motion, `p P`, `u` / `Ctrl+R`, `~`, `J`, `r<c>`, counts (`3w`, `2dd`), `v` / `V` visual
(`d x c y ~`), `i a I A o O` back to Insert. In Normal: **Enter** sends, **Esc** with nothing pending does the Esc of the
prompt (Esc: see above, j / k by visual row), the Ctrl / Alt / F keys stay the shortcuts.

**Transcript** like Claude Code: `⏺` the answers and the tool calls (`Bash(ls)`, `Update Todos` with its ☐ ◼ ☒ list),
`⎿` the first 3 lines of a result (`… +N lines`), `∴ Thinking` folded, the live thinking, and a state line while a turn
runs (`✻ Running Bash… (12s · ↓ 1.2k tokens · Ctrl+C to interrupt)`), pinned with the queued prompts just above the prompt, a short
transcript too; **Ctrl+O** unfolds the thinking and the results
(a click on a folded line - `… +N lines`, `∴ Thinking` - does the same, lit under the mouse; terminal and window).
Blank lines between the blocks (prompt, thinking, tool, answer; a result stays with its tool). The **Tokens** panel
tells the new tokens apart from the ones read again from the cache at every step of a turn (`3k +118k cache`: each
tool call reads the whole context again, cheap from the cache). The answers are **typed as they come** (`[ui] typewriter`, `typewriter_speed` characters / s): the agents often send
their tokens in bursts, the text still appears a few characters at a time (faster by itself when a long text is
behind, never more than ~1.5 s late), only what comes while a session is shown: switching to a session shows what it
has at once; `typewriter = false`: shown as received.

Panels of a session (enabled from the palette for every session of its kind - global, sub-global, sub-session, annex): **tokens** (last prompt, current one, total),
**context** (used / window; with Claude Code, like its `/context`, asked at its start, while a turn runs (every 15 s at
most), after a compaction and after each turn, without a word in the conversation, what came since counted in Messages (`~`): the real window (settings, `[sessions] context`), the auto-compact threshold, a bar coloured by part -
system prompt, tools, MCP, memory files, skills, messages -, the free room and the room kept for the compaction, the
parts with their tokens, deferred ones apart; while a turn streams the context and the current tokens grow in real time:
the prompt, the output and the results of the tools guessed at ~4 characters a token, marked `~`, replaced by the real
ones as soon as the API tells them), **cost** (session, the turn running guessed from its tokens, last turn, budget, 5 h /
7 d limits), **usage** (the vendor of the
session: tokens and cost today, the last 7 days, lifetime, with the breakdown the API gives - input, cache written (5
min / 1 h), cache read, output, thinking; the windows of the account; the budget left), **skills** (loaded,
available), **git** (branch, graph of the commits), **diff** (`git diff --stat` + diff), **tools** (timeline),
**files** (modified).

The numbers of **tokens** are the API's own (the `usage` of each answer: input, cache written 5 min / 1 h, cache read,
output and its thinking part), shown per turn and per session with their breakdown. The **usage** of Anthropic is
read from the transcripts of Claude Code (`~/.claude/projects`, `[usage] transcripts`, or `XCLUSTER_TRANSCRIPTS` in
the environment of the core - folders apart by `:`, empty: none): every session of this
computer, in xcluster or not, summed by day and model as the files grow (a message streamed is counted once).
Its **cost** uses the price of each model: `[usage.prices]` in `config.toml` (`"claude-opus-5-5" = 15` $ per million
input tokens, the output 5x, the cache written 1.25x / 2x, read 0.1x; or `[input, output]`), else the price **learned**
from the cost Claude Code tells for its own turns (`prices.json`, exact for its table), else the public table of the
known models; unknown: the cost says so. The **windows of the account** (5 h, 7 d, a model's 7 d, the extra usage
credits) come from the usage endpoint of claude.ai with the token of Claude Code (`~/.claude/.credentials.json`, sent
to that endpoint only, never shown or logged), read again once older than `[usage] account_refresh` (120 s), after a turn
and when the usage is asked - one read for every core of the user: its answer is kept in `~/.cache/xcluster/account-usage.json`,
an independent instance or a second core reads that copy instead of asking again, a lock keeps two cores from asking at once
(`[usage] account = false` keeps the ones the last turn told). The other vendors (codex, ollama...) keep the ledger of
xcluster (`usage.jsonl`, with the same breakdown from now on). `xcluster usage [vendor]` and the `usage`
tool give all of it as JSON (the breakdown, the windows, the source).

Model and thinking effort of a session (the same conversation goes on, the session started again): the palette
(*Model: ...* - the Claude aliases and ids, `ollama list`, `opencode models`, the `[models]` of the config - and
*Effort (thinking): ...*), `/model [id]` and `/effort [level]` (completed), `xcluster model / effort`, or the
global session (`session_set_model`). Effort: claude `--effort` (low, medium, high, xhigh, max), codex
`model_reasoning_effort`, opencode `--variant`; the default of new sessions is `[agent] effort`.
A model changed while the context is **still loaded** (its prompt cache alive, or a turn running) is **asked first**
(**Cancel** the default: a stray Enter changes nothing): the cache belongs to a model, so the next turn on the new one
reads the whole context again, written to its cache at full price; the popup tells how much (*84k tokens used by this
session*, or by the N sessions of *every session*). The palette, `/model <id>` and the page / app (a Cancel / Change anyway
popup, Cancel focused) ask it; a cache already expired changes at once (everything is read again anyway).
