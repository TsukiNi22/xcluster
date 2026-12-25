# Configuration

**Settings page** (F9 or the palette: *Settings*), like a BIOS setup: one tab per section (Interface, Agent,
Commands, Global session, Sessions, Voice, Keys), the help of the selected option on the right, `*` on the changed
ones. Terminal: `↑↓` select, `←→` / `Enter` change a choice / toggle / number, `Enter` edit a text, `Tab` /
`Shift+Tab` section, **Ctrl+S** save (the page stays), **F10** save & exit (when the terminal lets it through),
**Esc** exit: with unsaved changes it asks "Save the changes? (y / n)", y saves, any other key drops them. Window: a
tabs dialog (help on hover, Ctrl+S save, F10 / Save save & close; closed with changes: asked). The changes are written in `config.toml` - only the values, its comments kept - and
reloaded live; the options marked *applied at the next start* need a restart. Profiles, providers and own styles
stay in the file.

**Dangerous values are confirmed at the save**: bypassPermissions (new sessions, the global session), `allow_bypass`,
`bypass_to_global`, `extra_args` skipping the permissions, the web access without approval, open to the Internet
(`remote = router`), its shell, plain http, an MCP server added. A yellow **⚠** next to each setting that can be
dangerous, its name **red** while its value is the dangerous one. Changing it asks nothing; the save (Ctrl+S, F10,
Save, Esc then save) shows one popup listing them with their warning: save them, or back (nothing saved, the changes
kept). The quit key (Ctrl+Q) in the settings closes the page without saving (not asked; xcluster goes on). `:set` needs `:set!`; the control and the MCP refuse it without `confirmed` (the global session asks you first). Each option shows its help under it (the window) or on the
right (the terminal), in lines and steps (Web > Beyond the LAN: how to set up Tailscale or the router).

**What a setting needs and is missing** is told in red on its right (the terminal: `✗ …`, its details in its help;
the window: under it; the web page: under it): a program not found (the editor, the image viewer, the terminal of
the service, the program of an agent), `upnpc` for `remote = router` - and when it is there, the router refusing to
open the port or its public address unknown, with what to do in the box -, `tailscale` missing or not connected. When
a package installs it: `[i]` / *Install …* installs it at once (the terminal: `sudo <dnf | apt-get | pacman | zypper>`
in the terminal; the window, the web page: the password window of the desktop, `pkexec`). The save lists the changed
settings missing something with the dangerous ones: install, then save / save anyway / back.

**A long operation** (an action of the palette, a local `/command`, a `!command`, `/clear`, the opening of the web
access and its router, a package installed, the previous run restored) runs without freezing the interface and,
past 0.4 s, shows a popup in every interface like the map of the computer: its title, a spinner and its time, its
step now (stopping the agent, starting it, asking the router...), its done steps and what it told greyed scrolling
under it, then its result (✓, or ✗ then its failure popup); Esc hides it in the terminal (it goes on). The popups come
one after the other: several operations at once wait their turn (one shown at a time, each with its result), a
failure popup after the progress one; they show while the operation runs (the interfaces redraw meanwhile, the web
access opened without blocking them).

**What failed of what you did** (an action, a command, a prompt not sent, the settings not saved, a turn ending in
an error, the port of the router not opened, an install) opens a popup in every interface: what you did, where it
failed (its source), the error, **OK** (Enter, the default) or **Retry** (`r`: run again; failing again, its popup
again), and a third choice when one fits (`u`): the web access not opened because another program uses its port offers
**Use port N** - the next free port, saved in the settings, the web access opened on it. A request of the control socket (the CLI, a script, the MCP) is told by its answer only; the web page shows
the failures of its own requests the same way. The web line shows the public address only when it is reached for
sure (the router opened its port, tailscale connected, *Name from outside* given), else `outside ✕` and why.

**Settings shared, settings profiles.** Every xcluster of this computer - the main one, each independent instance,
the supervisor - reads the same `config.toml` and reads it again by itself when it changes (its date, checked every second):
a setting changed in one terminal, window or page is the setting of all of them. **Settings > Profiles** keeps named
copies of every setting (`<config>/profiles/<file>.toml`, private 0600, an index `index.json`): the first card
*Save the settings of now as…* asks a name (any text, 80 characters at most) and makes one; each profile has its card
(its note, created / saved dates, how many settings) with **Apply** (asked first: the settings before it are kept, *Undo
the last apply* puts them back), **Save the settings of now into it**, **Rename…**, **Note…**, **Archive** / **Unarchive**
(kept apart, at the end of the list) and **Delete**: to the trash, restorable for **7 days** (*Restore*, *Delete for good*),
then removed with its file. Applied, every xcluster of the computer follows it at once. The control commands
`profiles` and `profile` (`action` save | apply | undo | rename | note | archive | unarchive | delete | restore | purge,
`name`, `arg`) do the same from a script; the global session never changes them.

**Settings told to the sessions, Overview.** A setting that changes what an agent does (the model policy, the
orchestration, the work method, the questions, the rights of the sub-sessions, the MCP servers, the system prompts and
their files...) changed anywhere - the page, the file, `settings_set` / `config_write` of the global session - is told
to each session it concerns: a hidden note (`<xcluster-settings-change>`: what changed, before -> after, the part of the
system prompt it writes, as it reads now) given with its next prompt, or at the next step of a turn running. The global
session is never told its own change. `[agent] change_notes` says how it shows in their transcript: `hidden` (default),
`line` (one dim line, *⚙ told: ...*) or `full` (the note itself). A setting taken at the start of an agent only (its
tools, its system prompt: `mcp.servers`, `agent.questions`, `agent.workflow`, the prompt files...) leaves the session
*behind*: an idle one is started again on it (the same conversation) once its prompt cache is cold, for free; **Settings >
Overview > Restart the sessions behind** starts them now (the idle ones at once, the working ones after their turn), the
tokens they read again told first. The **Overview** page, apart at the end with *Debug* (their tabs on a line of their own,
a group of its own on the web page), gathers every such setting by theme with its value and its default when it differs
(`✱`; Enter / a click opens it on its page), the state of each session (up to date, a note waiting, behind until its next
start) and the last notes given, in full. The control command `restart_behind` (`apply`) does the same from a script.

**Dispatch reminder of the global session.** `[agent] delegate_reminder` keeps the global session a dispatcher with a
hidden `<xcluster-reminder>`, never in its transcript: `prompt` with each prompt you send it (never with a callback,
~100 tokens), `work` once a turn at its next step when it does the work of a project itself (an edit out of its folder,
a build, a test, five reads or commands), `both` (default), `off`. `xcluster send` / `xcluster spawn` typed by the global
session in its own shell answer back like its tools (`[reply from ...]`, `--no-reply` when not needed).

**Automatic savings** (`[agent]`, each on unless said): `poll_hint` (a long `sleep` / wait loop answered by one line of advice, a
PostToolUse hook `xcluster-run --hook post`), `rtk_hook` (a PreToolUse `rtk hook claude`, not in the auto mode), `lean_profile` /
`lean_deny` (a sub-session without those tools, other projects' skills `name-only`), `sub_connectors` (off: a sub-session without the
claude.ai connectors unless given), `list_reminder` / `code_nudge` (hidden lines once a turn), `report_rule` / `relay_batch` (what is told up, batched),
`compact_wait` (off). The hooks, connectors and skills go in `<runtime>/settings/<id>.json` (`claude --settings`).

**Context of a sub-session** (`[agent]`, taken at its next start): `task_tools` (`all`, `global`: the task list tools for
the global and sub-global sessions only), `sub_bash_max` (8000 characters of a command output read inline, the rest in a
file it is told; 0: as claude does), `sub_short_skills` (off: half the room for the skill list). A sub-session has no
`ScheduleWakeup` (in `lean_deny`): a `/loop` there needs an interval. Closing a session ends the commands its agent left
running; an update, a restart or an interrupt leaves them.

**Aliases of your shell** (*Settings > Aliases*, `<config>/aliases.json`): each alias with its value, its category
(dangerous, replaces a command, shortcut) and what agents do with it: `keep`, `bypass` (`command <name>`), `refuse`, or
undecided (the default of its category). `[agent] alias_rights` says who decides an undecided one: `undecided` (the
sessions too), `ask` (they propose, you decide), `off` (you alone). A decision of yours is never changed by a session.

**Code mode page.** *Settings > Code mode* (apart with *Overview* and *Debug*): the stats of xcluster's code mode and of
the code-mode skill (`codemode.py stats`, every Claude Code session of this computer) for a period (`[mcp]
code_stats_period`: `1d`, `7d` by default, `30d`, `all`), in total, by server and by profile; the skill's settings (its
priority `tokens` / `cost`, its sandbox - protected -, its hooks' thresholds) written in its own `config.json`; the
**route** of the custom servers - `[mcp] code_default` for all, `[mcp_sources] <name> = "auto" | "internal" | "external" |
"direct"` for one, a profile's `mode:` over both - and the profiles, read in full.

**Tools page.** *Settings > Tools*: every MCP tool (by server) and skill of the claude sessions, with its calls over
`[tools] period_days` and a tag (`rare_below`, `often_from`). A state each, kept in `tools.json`: `on`, `off` (refused),
`manual` (hidden until a prompt names it), `auto`; applied live within 5 s (`apply_flag_settings`).
`[tools] mode = "auto"`: past `min_history_days`, an auto line under `hide_below` calls goes `manual` (never the tools
the xcluster prompts name, nor `ask`).

**The Services tab** of the settings drives the sub services of xcluster, a card each (its state on the right
of its name, its details, its buttons; the terminal: ↑↓ a service, ←→ a button, Enter runs it, a click too; R reads
it again; the window, the web page: its buttons):
- **Service (systemd)**: the wake phrase while xcluster is closed (its detector hears it and opens a window or a
  terminal: what it opens is *Interface > Front-end*, the terminal *Interface > Terminal emulator*, its microphone
  *Voice > Microphone*, its wake phrase *Voice > Wake phrase*: no page of its own, nothing set twice); installed / active / enabled (debug), its last journal lines greyed; Start, Stop, Restart,
  Enable / Disable, Setup, Remove (asked first). Its detector is paused while xcluster runs (the microphone is
  the voice's of the core): what is heard now is under *Voice*.
- **Web access**: open or closed, its address and code, outside reached or why not; Open / Close now, New code, Ask
  the router again.
- **Processes and version**: this interface's version and the core's (pid, uptime, build), what the last versions
  brought; the memory of the core, of each interface and of each session with what runs under it (its shells, its MCP
  servers), in all; the tokens of this launch; Stop the shells of a session, or every shell (the sessions go on).
- **Core**: its pid, since when, its version / build, who started it (an interface, the systemd service, `serve`), the
  platform it runs on (OS, Wayland / X11, desktop, terminal), its memory, **its interfaces by kind** (terminal, window,
  web terminal, with their pid), its sessions working / queued, **in background since when** and when it will stop,
  the quit choice, its socket and log, the debug state; Restart (its interfaces start it again, the sessions resumed)
  and Stop all (both asked first, in a popup telling what they do) - not offered when the core is the interface
  itself; Keep in background / Leave background; Open its log, Open the debug log (from the computer only).
- **Voice**: listening or not, **what it hears now** (what is being said, the transcriptions waiting, live), what is
  missing; Listen / Stop, Mute.
- **MCP servers**: the ones given to the global session; Restart the global session.
- **Outside (router / tailscale)**: reached or why not, upnpc / tailscale present; Ask the router again, Remove the
  redirection (UPnP), Tailscale up.

**Limits** (settings > *Sessions*): the prompt history (↑, Ctrl+R: `history.jsonl`) keeps its newest **1000** prompts
(`history_limit`), each conversation kept here (`logs/<session>.jsonl`, with its pictures and display blocks) its
newest entries within **25 MB** (`transcript_limit_mb`, checked at its start and every minute); the conversation of the
agent itself is never touched; 0 = no limit. **Keep warm** (`[sessions] keep_warm`: `off` by default, `chosen`, `all`, `background`): an idle
session is woken up a little before its prompt cache expires (`keep_warm_ttl` 5 min, 60 with a 1 h cache; `keep_warm_margin` 45 s, 16 at least: checked every 10 s
before), a tiny turn the agent answers *ok*, so its context is never unloaded; kept so for `keep_warm_hours` (2; 0: never stops) after its last real
use (a prompt, a take-back, `/keepwarm`): past it the session is no longer kept warm and its ♨ goes away, told once in a notice; a prompt or `/keepwarm` warms it again; never when it works or asks, an update switching or not (its wake-ups are not held). The cache counts from the last request the agent **answered**: a wake-up sent and never answered (an error, a process that died) refreshed nothing, so it is tried again until the cache really expires; a wake-up refused, a cache that expired before one could run, or the `keep_warm_hours` stop are told in a notice of the session (topic `keepwarm` of the debug log). A wake-up never piles on the previous one: when the last prompt of the session is still a
wake-up (nothing real since, its background not running: taking it back restarts the agent, which would stop its background), that one is **taken back** first (a rewind of Claude Code, its backup not kept) and the same prompt sent
again on the same cached prefix, so the conversation holds one wake-up at most instead of one more every 5 min (its context, and
the cost of every later turn, never growing with them); a session not of Claude Code, or a compacted one, gets it after as before. A wake-up is **silent**: no notification (desktop, page, app), sound, face, notice nor reply to the global session, and the device that sent the last real prompt is still the one told of the next turn. Its background running (shells / agents) changes nothing: an idle session waiting on a long compilation is woken up like any other
(its context not unloaded then loaded again when it ends); the `background` mode keeps warm only those sessions, and leaves them to cool
once it ends. `/keepwarm [on|off]` (or the palette) marks a session (the mode becomes
`chosen`; the mark is saved, kept over a restart or an update); the sessions kept warm show **♨** in every list. The wake-up counts from the **last request** of its agent, kept over a take-back (Esc: the entries
after the cut are gone, not the cache of its prefix, so a session taken back is still kept warm; a take-back counts as a use for
`keep_warm_hours`), not from when
the core or the mode started (a core restarted 4 min after the last prompt wakes it 15 s later, not 4 min 15 s). Turned on while its
cache **already expired**, it asks first (**Cancel** the default): kept warm anyway, one turn runs at once and reads its whole context
again (cached again, the cost of a new start), then it is kept as usual. The **Cost** panel (terminal, window) and the session line of
the page / app show its **cache**: `3:42 left` counted down, `in use` during a turn, `expired 12 min ago`. **Context at most** (`[global] context` for the global session, `[sessions] context` for the
others: `auto` by default, `100k` to `1M`): the conversation is compacted once it reaches this size (Claude Code:
`CLAUDE_CODE_AUTO_COMPACT_WINDOW`, given at every start), so every turn costs less and a wake-up after its cache expired reloads
200k tokens, not 1M. The global session may give a sub-session its own when it starts it (`session_spawn` `context`: `150k` for a
small fix, more for a long refactor); kept with the session, out of 100k..1M refused. **In memory** (what the interfaces show) each transcript keeps its newest entries
within **1 MB** (`memory_mb`) and all of them together within **100 MB** (`memory_total_mb`: past it, the oldest entries of each
leave the memory); the size counts, not a number of entries (`memory_entries`, off by default, adds one). A few heavy entries
(file cards and the pictures of their previews) never leave the screen almost empty: past the budget its **last 60 entries** stay
while under 8 MB. Scrolled to its top, a transcript draws more of its entries, then reads the older ones again from its log
(`older`: the core keeps them while they are read, every interface sees them), up to its very first entry; a `↑ N older entries`
mark tells how many are left. A transcript too short to fill its view (terminal, window, web page) reads them **at once**, without
scrolling. **Idle agents** (`[sessions] sleep_idle_minutes`, off by default, 60 at least, 65 advised): an agent idle that long, with
nothing running, queued, scheduled or kept warm, has its process ended to give its memory back; the session stays open and the next
prompt resumes the same conversation (its prompt cache has expired by then).

**The core lost** by a terminal, a window or the page (killed, crashed, being restarted): a *Reconnecting* popup over
everything - since when, the tries, the next one (1, 2, 4... 10 s apart; the core started again when it is gone, its
sessions resumed), **Retry now** (r / Enter) and **Quit** (q); it closes by itself once the core answers.

**Debug** (settings > *Debug*): a **showcase** of everything xcluster can show, shown for real on the interface
you are on (the terminal, the window, the web terminal, the page or the app), in a session of its own (*showcase*, its
agent never asked anything: nothing spent, delete it when done): *Show everything* in a row, or one by one -
*Display blocks* (every block the agents use: markdown, callouts, code, table, bar / line / pie charts, progress,
metrics, heatmap, image, svg, Graphviz diagram, diff, json, tree, terminal output, checklist, steps, timeline, kanban,
buttons, form, details, compare, math, audio, files - with a table of how this platform draws each one),
*Questions popup* (a single choice, a multiple choice, Other, the chat about them, the review, answered here and sent
to nobody), *Questions in categories* (the menu of the categories, a category, its review, Submit with questions left), *Permission popup* (Allow / Always / Deny, nothing run), *Session states* (working, waiting, error, idle:
the icons, the titles, the face), *Progress popup*, *Failure popup* (OK / Retry), *Notifications* (the desktop or
the phone, the notices). The buttons and forms of the showcase say what they would do instead of sending it. *Sounds* is
a soundboard: each sound of the notifications (and all of them in a row) played on the computer of the core, whatever *With a
sound* says, the settings staying open. The
questions of the settings are popups too (save the changes, a risky action of Services, dangerous values), and the
terminal is given back clean (mouse, screen, cursor) even when the interface crashes. A trace file for a bug report
stays possible from `config.toml` only (`[debug] enabled = true`, `topics`: `~/.local/share/xcluster/debug.log`).

No flicker: every frame of the terminal is written at once inside a synchronized update (`?2026`) with the cursor hidden while
it is drawn, and a frame identical to the one before is not written at all (the once-a-second timers used to hide / show the
cursor again each time, restarting its blink); the window and the web terminal show a frame of the interface only once whole.

Each action runs with the progress popup and, failing, the failure popup (OK / Retry). *Refresh* (`[services]
refresh`): `live` (what changes at once; the slow parts - systemd, its journal, tailscale - read every *Delay*),
`interval` (everything every *Delay* seconds), `manual` (R / *Read again*, and after each action). The control:
`services` (the state, the card of each one), `service_act {service, action}`.

**Search a setting**: by its name (its label, its key: c2dmp-hsm, a typo found) far before the words of its
description, the closest first, each hit telling where it matched (*name* / *description*). In the settings page:
`/` or Ctrl+F (terminal), its field at the top (window, web page; Ctrl+F); Enter / a click opens its page on it. In the
palette (Ctrl+K): the settings found come after the actions (`setting:` alone: only them; the action *Settings:
search one*), Enter opens the settings page at it.

`~/.config/xcluster/config.toml` (written commented on the first run, reloaded when saved): interface
(`frontend`, `layout`, `style`, default `panels`, `restore = ask | always | never` (default ask: r restore / n new / q quit at every start when there are previous sessions), `notify`), `[agent]` provider
and permission mode, `[commands]` of the drivers, `[global]`, `[sessions]` (`trash_days`, `max_parallel`: the parallel sessions, `task_queue`: the tasks waiting for a place, of the task
queue, `budget_usd`, `prompt`: the system prompt of every sub-session, `~/.config/xcluster/sessions.md`, an
empty file: none, edited from the settings page or the palette, taken at the next start of each session), `[voice]`, `[keys]`, own `[styles.<name>]` (built-in: `html-light`, `html-dark`, `nord`,
`gruvbox`, `solarized-light`, `mono`), `[profiles.<name>]` (folder, backend, mode, first prompt, extra arguments) and
own `[providers.<name>]`. See [`templates/config.toml`](../templates/config.toml).

| Variable | Effect |
|---|---|
| `XCLUSTER_CONFIG_DIR` | config folder (default `~/.config/xcluster`) |
| `XCLUSTER_DATA_DIR` | state, trash, history (default `~/.local/share/xcluster`) |
| `XCLUSTER_SOCKET` | control socket (default `$XDG_RUNTIME_DIR/xcluster/control.sock`) |
| `XCLUSTER_BACKEND` | same as `--backend` |
| `XCLUSTER_RTK` | same as `--rtk` |
| `XCLUSTER_SCREENSHOT` | debug of the window: saves it to this PNG after 3 s then quits (`QT_QPA_PLATFORM=offscreen`); with `XCLUSTER_SCREENSHOT_SETTINGS=1` the settings page too (`<file>-settings.png`) |
