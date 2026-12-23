# Usage

## Launch

```bash
xcluster                          # terminal interface when in a terminal, else a window
xcluster --gui                    # window (fails when Qt6 is not built in or there is no display)
xcluster -g --tty-mode            # the window showing the terminal interface ([ui] gui_mode = tty keeps it)
xcluster --tty --layout grid      # terminal, sessions in a grid (list | grid; `tabs` is for the window / web page, the terminal shows the list)
xcluster --backend ollama/qwen3-coder   # backend of the new sessions for this run
xcluster --restore | --fresh      # previous run: restore / start new, without the start menu (default: the menu)
xcluster --rescan                 # ask at start to sync the map of this computer (even recent or refused)
xcluster serve                    # no interface: driven by the commands below and the MCP server
xcluster --demo [--web]           # the demo: fictional projects, sessions, tasks, schedules (nothing real, nothing spent; see Demo mode)
```

## Headless commands

Headless commands, on the running instance (`--rtk` compact output for an AI, `--json` raw):

| Command | Effect |
|---|---|
| `list` | sessions: state, backend, tokens, context %, cost, pending permissions |
| `status <s>` | details and the last 20 messages (`<s>`: id, name or name prefix) |
| `spawn [folder]` | new session (`--name`, `--backend`, `--mode`, `--profile`, `--prompt`) |
| `send <s> <text...>` | prompt (queued when the session works; `--force` ignores the budget); a local command (`/clear`, `/model`, `/mode`...) runs as typed in the prompt; not in the prompt history |
| `allow <s> [allow\|always\|deny]` | answer the pending permission |
| `model <s> [model]`, `effort <s> <level>` | model / thinking effort of a session, same conversation (`model <s>` alone: the current one and the choices of its backend) |
| `usage [vendor]` | tokens and cost per vendor (anthropic, ollama, openai...) today / last 7 days / lifetime, the 5 h / 7 d limits left |
| `tokens [md\|rtk\|json\|html\|pdf] [sections] [file]` | where the tokens go: by kind, origin of the turn, part of the context, tool, session, model, day; the hot spots (html / pdf: a file in `exports/`) |
| `mode <s> <mode>` | `auto`, `manual` (= `default`), `acceptEdits`, `plan`, `dontAsk`, `bypassPermissions` |
| `interrupt <s>`, `rename <s> <name>`, `cd <s> <folder>` | stop the turn, rename, move to another project |
| `close <s>`, `trash`, `restore <s>`, `purge [s\|*]` | to the trash (kept `trash_days`), list, restore, delete for good (one, the expired ones, `*` all; palette: *Archived sessions…* - their list, each one restored or deleted for good, the whole trash emptied) |
| `task add [--target T] [--after t1,t2] <prompt>`, `task list`, `task cancel <t>` | task queue (every option of `task_add` through the MCP, below) |
| `schedule add <when> <text> [--target s] [--every N] [--notify]`, `schedule list`, `schedule cancel <w>` | at a time (`+30m`, `+2h`, `HH:MM`, `YYYY-MM-DD HH:MM`), repeated every N minutes or once: a prompt to a session (the global one by default) or a desktop notification |
| `search <text>`, `export <s> [file]` | full-text search in every history, Markdown export |
| `remote on\|off` | Remote Control of the global session |
| `machine sync [--yes]` / `show` / `path` | map of this computer for the global session (asks first, `--yes`: not) |
| `providers`, `notices` | backends and their state, last events |
| `web [on\|off\|pin\|devices]`, `web approve <id> allow\|trust\|deny`, `web kick [ids\|all]`, `web untrust [ids\|all]`, `web ban <ids>`, `web unban [ids\|all]` | web access on this LAN: its address, its code, its devices (waiting, connected, trusted); open / close it for this run, a new code, a device waiting answered, devices out (all: a new code), trusted no more |
| `external [agent]` | the conversations of the agents opened outside xcluster (Claude Code, Codex, opencode, Qwen Code): agent, id, age, folder, title |
| `import <agent> <id> [--name n] [--fork]` | one of them opened here as a session resuming it (its transcript shown); `--fork`: a copy (Claude Code), the original untouched |
| `fork <s> [--name n]` | a copy of a session of Claude Code: its conversation so far, each one goes on apart |
| `engines` | the engines of the voice: what each one handles, its limits, its free use, its links, ready or not (no running instance needed) |

## Keys

Keys of the interfaces (every one set in `[keys]` / the settings page, alternatives with `|`):

| Key | Action |
|---|---|
| Ctrl+K | command palette (every action: new session, modes, panels, styles, layouts, providers, voice...) |
| F9 | settings page |
| F10 | statistics (the Stats session) |
| Alt+G | the graph view (terminal): the global session in the middle, the sessions around it (see below) |
| F1 | every key |
| Alt+1 .. Alt+9 | session N |
| Ctrl+N (Alt+N) / Alt+P | next / previous session |
| Ctrl+B then ← → ↑ ↓ | session on the left / right / above / below (grid: rows and columns) |
| Alt+↑ ↓ ← → (`session_up` ...) | the same without the prefix; Alt+PageUp / Alt+PageDown: a page of sessions (the grid: its rows), Alt+Home / Alt+End: the first / the last session (also after Ctrl+B: PageUp / PageDown / Home / End); the list and the grid scroll to keep the session in view |
| wheel (terminal) | over the **list of sessions**: scrolls it (↑ n more / ↓ n more), the Tasks entry stays on top and a click on a session works as ever. Over the **grid**: the cells keep a minimum size (38 x 8) and the rows that do not fit scroll (`rows 1-3 of 5`, ▲ ▼ clickable), Ctrl / Shift + wheel scrolls the transcript there |
| arrows (terminal, grid layout) | **empty prompt**: ← ↑ ↓ → move the focus between the cells (up / down: same column, from the top row to the last and back, a shorter last row: its last cell; left / right turn inside the row); a prompt being written: the arrows edit it as ever (history on ↑ / ↓ of an empty prompt: Ctrl+R in the grid), Alt + arrows always move |
| Shift+Enter (terminal, grid layout; `grid_open`, also Alt+O) | **opens** the focused session in the list layout (nothing sent, no new line); Alt+Enter still inserts a new line, Enter sends. Needs a terminal that reports Shift+Enter (kitty, foot, wezterm, ghostty...), else Alt+O |
| Ctrl+G | the global session |
| Ctrl+T | new session |
| Alt+Q | the question waiting: its popup put aside (it waits, a chip in the bar) / back to it, from any session |
| Ctrl+W | close the session (to the trash) |
| Ctrl+Shift+T, Ctrl+Shift+R (terminal: Alt+T) | reopen a closed session (list of the trash) |
| Alt+Y / Alt+A / Alt+D | allow / always allow / deny the permission |
| Ctrl+C | a prompt written: clear it, the running turn goes on (copy when text is selected); an empty prompt: stop the running turn; nothing running: twice within 2 s quits |
| Ctrl+Q | quit, from anywhere (a dialog open too); the questions at start (restore, map of this computer) also quit with `q` / Ctrl+C / Ctrl+D / Ctrl+Z, asked again at the next start. SIGINT, SIGTERM, SIGHUP (terminal closed), SIGQUIT: the same clean quit (sessions saved, terminal restored) |
| | **Queues kept**: the prompts waiting in a queue are saved with the state; after a quit, a crash or an update they are sent again to their session, in their order, once it runs. **A session still working** (or prompts queued) when the last terminal / window quits: a popup asks (`[ui] quit_background = ask`) - **keep them running in background** (the core goes on without interface, its web access closed, and stops by itself once every session is idle for 5 s; `xcluster` opened again meanwhile attaches to it and shows them, and the web access closed by the background opens again), **stop everything** (the turns interrupted, the sessions kept for the next start) or back; `always` / `never` skip the popup. Without the shared core the terminal stays busy meanwhile (closing it is fine: the sessions go on); a desktop notification tells when the background core stopped |
| Shift+Tab | next permission mode (auto, acceptEdits, plan, bypassPermissions, manual) |
| text fields (terminal) | every popup that takes text (the **Other** answer and the **chat** of a question, forms, settings values and search, palette / history filters, rename / describe / cd / vocabulary, the plugin source) is a real line editor, the same code as the prompt (`LineEditor`, on `cluster::Editor`): `←` `→` one character (an emoji, an accent: one cell), `Ctrl+←` `Ctrl+→` / `Alt+b` `Alt+f` one word, `Home` `End` / `Ctrl+A` `Ctrl+E` the line (`Ctrl+Home` `Ctrl+End` the text; **Other** and the chat of a question are the editor of the prompt itself: completion, blocks, pictures), `↑` `↓` a visual line in a field of several lines (the chat; a single line keeps them for its list), `Delete` / `Backspace` one character, `Ctrl+Backspace` / `Alt+Backspace` / `Ctrl+W` the word before, `Ctrl+Delete` / `Alt+d` the next word, `Ctrl+U` / `Ctrl+K` to the start / the end of the line (kept: `Ctrl+Y` puts it back), `Ctrl+Z` / `Ctrl+Shift+Z` undo / redo, `Shift` (+ `Ctrl`) + arrows / `Home` / `End` select (typing replaces the selection), `Ctrl+Shift+C` / `Ctrl+X` / `Ctrl+Shift+V` (`Ctrl+V`) copy / cut / paste (the bracketed paste of the terminal too), the mouse: click places the cursor, drag selects, double click takes a word. The cursor and the selection are cells of the frame (no terminal cursor to hide, no flicker); a long single line scrolls sideways around the cursor with `…` marks, several lines wrap and scroll. A value stays in its field when the popup is left and entered again (the question popup: Enter validates, the arrows between questions never change a validated answer). The prompt gets the keys it did not have (words, kill ring, `Ctrl+Backspace`...) where no action of `[keys]` uses them; a password is typed blind (append / Backspace only) |
| Shift+PageUp / Shift+PageDown | jump to the start / the end of the transcript (the end follows again); many terminals keep these for their own scrollback: **Ctrl+Home / Ctrl+End** always arrive (also in the web page / the apk; palette: Go to the start / end of the transcript; config `[keys]` `transcript_top` / `transcript_bottom`) |
| Ctrl+F | search in the transcript (Enter / ↑ older, ↓ newer, Esc close) |
| F2 (list → grid → graph) / F5 / F6 / Ctrl+Q | layout / push-to-talk / stop speaking / quit (the sessions are kept; one still working: asked - kept running in background, or stopped) |
| PageUp / PageDown, wheel | scroll the transcript |
| Ctrl+O | thinking and tool results in full / folded (like Claude Code; a click on a folded line - `… +12 lines (Ctrl+O to expand)`, `∴ Thinking` - does the same, lit under the mouse); a turn running: its rounds, a request to the model a line (`#3  wait 2s · thinking 6s · Bash ×2 (ran 6s)`, the last 8), each told in words under it (`↳ ran `cmake --build`` · edited Session.cpp · asked: …`) and the picture a call read or made (a screenshot: `📷 path`, a click opens it in the terminal, a link in the window, its path on the page) and all its tools running (folded: its step and how long - the request sent, its context read, thinking estimated when its text is hidden, the API retried with its error, a hook, the context compacted -, 4 tools with their input, the tokens as they come); why it waits under it (`⎿`): the request sent and its context to read, a tool call checked by the classifier of the auto mode, Claude Code handling the answer, the API slow (busy, a long context read again), your limits close |
| scroll anchoring | scrolled up in the history, the view **stays exactly where it is** when text is added at the end, an entry below grows (streaming, tool output, a display updated) or one above changes height (folded, expanded, re-wrapped): the first line shown keeps its entry (terminal: anchor entry + line; window: the `xc-e<n>` anchor + pixels; web page / apk: the first message shown). Only at the very end does the view follow the new output. New output below shows a cue on the bottom edge (terminal `↓ n new line(s)`, window / web page / apk `↓ new output` button): a click, Shift+PageDown or Ctrl+End jumps to the end and follows again; the cue goes away at the end. Sending a prompt jumps to the end; every session keeps its own place; the lists / panels drawn again keep their scroll |
| mouse drag (terminal) | select in the transcript or the prompt: copied when released (like Claude Code; the window: as any text). A drag that starts inside a fenced code block stays in its text (no box border, padding, header or neighbouring text) and copies the code as written (tabs, own trailing spaces and blank lines kept; a long line wrapped on the screen is copied as one line); a drag that crosses a block copies its code without the box too. The `⧉ copy` button (a plate; underlined under the mouse, `✓ copied` for 1.5 s) copies the whole block |
| F4, `/continue`, `/retry` | **Retry now**: an error of the API or of the connection being retried after a wait (`⎿ ... F4 retry now`): asked again at once; **Continue**: a turn stopped (Ctrl+C, Esc, an error): it goes on where it stopped, in the same conversation, nothing to type; also the palette, *retry now / continue* in the header of the window, a button next to Stop in the web page, `xcluster continue <s>`, the global session (`session_continue`) |
| `/model`, `/mode`, `/effort` alone | a picker of their choices, the current one marked (the terminal and the window: the palette on them; the web page: a list, ↑↓ Enter Esc), (a model / effort change keeps the running prompt and the queued ones: sent again to the restarted session; `tests/agent/model_change.sh`), then **where it applies**: this session (Enter at once), the global session, every sub-session, every session, one session only, or the next new sub-sessions (their default in `[agent]`); also `xcluster` command `apply` {kind, value, scope}; `/restore` alone: the trash |
| categories and tags | one **category** (a word: `bugfix`, `docs`...) and several **tags** per session, set by the global session (`session_describe`: `category`, `tags`, `add_tags`, `remove_tags`; its prompt tells it when) or by you (`/category <word>`, `/tags a b` or `+a -b`, the palette *Category* / *Tags*, `xcluster label <s> --category c --tag a,b`, the web page: a click on them or the menu of a session); no model is called. Kept with the session (the trash, a restore, `/clear`). Shown as coloured chips under the description of each session (terminal, window, web page), in `/info`, in `session_list` / `session_status` / `xcluster list`. `session_list` filters: `category`, `tag`, `state` (open, `archived` = the trash, `all`, or a state); `search` and `xcluster search` find `#tag` (labels only) or the text in a label; the palette finds a session by its category / tag (*Open ...*). The list is **grouped by category** with `[ui] group_by_category` (settings, the palette *Group by category*, `/group`, the *Group by category* button of the web page) - **nested by the taxonomy** (below). **Taxonomy**: categories and tags form a forest - each node has an optional parent (another category / tag; none: it hangs under the root `global`), stored in `taxonomy.json` of the data dir and sent to every interface. A session hangs under its **primary** label (its category, else its first tag, else `global`): the grouped list (terminal, window, web page, app) nests its heads by the path of that node, and the **Hub** graph (web page, window, app: right click / the bar) becomes a tree - `global` at the root, the category / tag nodes coloured like their chips with the number of sessions below, the sessions as leaves (state colour), nodes that fold, *Focus* on a node (its descendants only), *By every tag* (a session under each of its labels), archived sessions greyed, a click on a node filters the session list to what is below it; the ring stays one click away. Edit it by hand: the graph (*Set parent*, *Rename*, *Merge into*, *Delete*, *Add node*), the palette (*Taxonomy: ...*), `xcluster taxonomy [set_parent <node> [parent] \| rename <node> <new> \| merge <node> <into> \| delete <node> [strip]]`, or by the global session's tool `taxonomy` (`list`, `set_parent`, `rename`, `merge`, `delete`; refused while the setting *Global session can edit the taxonomy* / `[agent] taxonomy_edit` is off; a cycle is refused, deleting a node moves its children to its parent). `session_list` filters `category` / `tag` also match the sessions under the labels below them (`descendants: false`: the label itself only), `under` takes any node |
| short descriptions | a few words under the name of each session (the terminal, the window, the web page, the trash, the completions, `xcluster list`): the title Claude Code made, else written by a model after its 1st, 3rd, 9th... turn (its own process, nothing kept: the provider of the session, haiku for Anthropic, or any `[sessions] describe_model = <provider>/<model>` or a model alone: codex / OpenAI, opencode, qwen, a local Ollama...), else its first prompt (`[sessions] describe = model / prompt / off`); given with `/describe <text>`, the palette, `xcluster describe <s> <text>`, the web page (a click on it) or the global session (`session_describe`): kept; empty: written again |
| where a session runs | its header: its folder (a click opens it), its git branch, the computer, the pid of its agent; the palette: *Open its folder*, *Open a terminal in its folder* (ptyxis, gnome-terminal, kitty, konsole, alacritty, xterm...) |
| `/` anywhere | a `/word` is completed anywhere in the prompt: first, every command; later, the skills (yours, your plugins', with their description) and the commands of the agent, known from the start of the session; each entry has a coloured **badge** with its source (terminal, window, web page): `local` (xcluster's commands, your own skills), `built-in` (the agent's), the name of a plugin, the slug of an imported link; and a **cost badge**: `local · 0 tok` (xcluster alone, the session not woken), `agent · 0 tok` (the agent's CLI without its model), `tokens` (a turn of the model), its legend under the list. **The same name twice** (xcluster's `/context` and the agent's, your skill `export` and xcluster's `/export`...): both listed, the one chosen keeps an id hidden after its name (invisible Unicode tag characters, one block with its last letter for the cursor and Backspace): the core runs xcluster's command or sends the agent's one / the skill to the agent, the id removed before anything reaches the agent or the transcript; a `/name` typed by hand stays xcluster's command |
| colours of the prompt | typed in the prompt, a `/command` / `/skill` that exists (`/<plugin>:<skill>` too) is coloured like the `@files`, `::sessions` and `[Pasted text]` blocks (terminal, window, web page), and the first word of the prompt is flagged in red when no command nor skill has that name (a later unknown `/word` may be a path: left alone) |
| mouse click (terminal) | a session (list, tab, grid cell), the keys of the top bar, the answers of a permission, the items of the palette / history / question / dialogs, the settings (tab, line, its value: changed), a display (a checklist item ticked, a button, play, the form, details); the wheel: the item above / below in the lists |

> [!NOTE]
> Most terminals keep Ctrl+Shift+<letter> for themselves (new tab) or send it as Ctrl+<letter>: the Alt+ alternatives
> are for them; the window gets every key. The terminal decodes the extended sequences (CSI u / modifyOtherKeys) of
> the terminals that send them.

## Completion

bash, zsh and fish complete the commands, the flags and their values: sessions, the trash, tasks, providers, backends,
profiles, styles, modes, layouts and folders. The packages install them ([install](install.md#completion));
`xcluster --completion bash|zsh|fish` prints them, `xcluster __complete <kind>` gives the values of the running instance.

## Documentation

The documentation is online: https://tsukini22.github.io/xcluster/docs/ (user guide, concepts, reference, security; EN and FR).

| Where | Opens |
|---|---|
| the **?** of a screen (settings, question, graph, orchestrator, tasks...) | its page |
| the palette: *Docs: ...* (terminal, window) | a page per screen |
| `xcluster docs [open\|search\|url] [words\|page]` | the browser, a search in the shell, the address |
| the MCP tool `docs` (search / page / open) | the same, for the global session |
| `/docs` of the web access | a redirect to the site |

The search reads the index of the site, kept a day in `<data>/docs` (offline: the copy kept).
The sources are in `docs/site/`, built by the `better-html-doc` skill and published by `Docs - Pages (CD)`.
