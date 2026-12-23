+++
title = "The interfaces"
summary = "Terminal, window, web page and phone: the same sessions everywhere, in sync."
section = "guide"
order = 30
keywords = "supervisor superviseur instances update terminal tty window gui qt web page phone android app headless serve shared core hub grid board"
+++

Every interface is a view of one **core** (`xcluster serve --linger`, started by the first terminal or window). Several terminals, windows, web pages and phones can be open at once, in sync: the same sessions, prompts, questions and notices (`[ui] shared_core`, on). Closing one leaves the others; the last one closed stops the core, unless the [background service](page:settings#service) is the core.

## Terminal {#terminal}

`xcluster` in a terminal (or `--tty`). Built with FTXUI: a list of sessions, the conversation, panels, popups, the mouse (click, drag to select, wheel) and the keys of [the keys page](page:keys).

- Layouts (`F2`, `--layout`): `list` (list plus active panel) and `grid` (every session in a cell; arrows move between cells on an empty prompt, `Shift+Enter` / `Alt+O` opens one). See [Layouts](page:layouts).
- `Alt+G` opens the [graph view](page:taxonomy#graph): the global session in the middle, the sessions around it.
- `Alt+V` (Ctrl+K *Vision*, `/vision`, 3.5.0) opens the **vision view**: the counts and the overall progress, then a card per project in groups, what matters first: *needs you* (a permission or a question), *working*, *steps left*, then *idle* and *done* on one line each. A card tells its state (mark, word, colour of the theme), its progress, what is asked, the current and next steps, its summary and its sessions by name. Built from the code only: 0 token. In the terminal (3.23.0): 1 to 3 columns by the width, the arrows choose a card, `Enter` opens its details (every step, summaries, sessions, files changed) then goes to the chosen session, `t` shows the timeline, one row per project (`✓` done, `─` worked, `▶` running, `···○` to come), `Esc` goes back or closes; a click chooses, a second one opens, the wheel scrolls. The window and the web page show the same groups in the same order, **draw** the timeline (SVG, 3.6.0) and add the thumbnail of the last picture made in the project (a png, jpg, webp, gif or svg up to 3 folders deep). When a project changed and the view is open, a small model (Haiku) writes its one-sentence gist in the background (cached, 30 a day at most, never while the view is closed); the card says *summary coming…* meanwhile.
- A **badge per session kind** (3.5.0): root `◆`, global `◈`, sub-global `◇`, sub-session `▹`, annex `◌`, each in its colour, in the list and the header.
- `☾ awake` in the header while *Run while asleep* is on (`/awake`, Ctrl+K): the computer does not sleep (idle, sleep menu, lid) while a session works; on battery under 20 % it sleeps as usual.
- `Ctrl+T` opens the new session form: folder, kind, parent, name, backend (an empty folder: a neutral session in a scratch folder). See [Session trees](page:session-trees#new).
- The list and the grid show one header bar per tree and the **Annexes** group at the bottom.
- The terminal stays in the foreground: `Ctrl+Z` is undo in the prompt, never a suspend.
- Images in the transcript need `chafa` or ImageMagick (`magick`).
- The **translated view** (3.13.0, [language]): the English answers, the titles and the questions of a popup shown in your language with a dim tag `(translated en→fr)`; Ctrl+K *Original* shows the originals again. The window and the web page show the same tag: click it for the original. See [Settings](page:settings#language).

## Window {#window}

`xcluster --gui` (built when Qt6 Widgets is found): the same features in a native window with tabs, a header per session, dialogs for settings and a hub graph. `xcluster -g --tty-mode` shows the terminal interface inside the window (`[ui] gui_mode = tty` keeps it). The service opens it when you say the wake phrase.

## Web page {#web}

Open the web access (settings *Web*, the palette *Web access: open*, `xcluster web on` or `--web`) and a browser on the same network drives xcluster: sessions, transcripts, prompts, Stop, permissions and questions, new sessions, settings.

- **Views** (the same five in the terminal, the window, the page and the app; every start on the list): *List*, *Grid* (a tile per session, the Tasks as the last one), *Graph* (global, then the categories / sub-globals of the [taxonomy](page:taxonomy), then the sessions), *Hub* (every session around global) and *Tree* (sessions by folder).
- **Getting in**: https with a certificate of your own authority (trusted once per device from the login page, no browser warning afterwards), a **6-digit code** that changes at each opening, then **your approval** on the computer (*Allow*, *Allow and trust*, *Deny*). Trusted devices come back by themselves.
- **Terminal mode**: the ⌨ button runs a real `xcluster --tty` for that device in the browser.
- **Beyond the LAN**: `[web] remote = tailscale` (recommended) or `router`. See [Security](page:security).
- **Docs**: this documentation is served by the core at `/docs` and opens in a panel with `Ctrl+K` then *Docs*. Without the web access, `xcluster docs serve [port] [lan]` serves it alone, read only (port 8790, this computer only unless `lan`).

By default only private addresses of the subnets of your computer are served, and from the page you cannot open a shell or change the web settings unless you allowed it (see [Security](page:security)).

## Phone {#phone}

Any phone browser works. On Android the page offers an **app** (`/app.apk`): the same page in a thin shell that trusts your computer once, shows the notifications of the desktop, and can use the microphone. See [Notifications and the phone app](page:notifications-apk). iPhone: the browser page, with the certificate steps shown on the login page.

## Simple mode {#simple}

`xcluster --simple` (or `--ipad-kid`) opens a calmer interface in every front end, in English or French (`[ui] language`); `[ui] mode = "simple"` keeps it. The home shows what needs you first (questions and permissions answered there), then one card per helper (session) with what it does in plain words, its state and its time; a card opens its conversation with the same prompt as usual (`/`, `::`, `@`). A *New task* tile asks the assistant, which decides how to split the work. Its settings have six pages: *General* (language, look, notifications, back to the classic interface), *Account & provider*, *Assistant* (how it splits the work, how smart, what to ask first, helpers at once), *Phone* (the web access and its QR code), *Shortcuts*, *About* (version, docs, all settings). `F10` opens the statistics.

## Independent instances {#instances}

An independent instance is a xcluster of its own: its own sessions, its own global session, its own core; nothing shared with the main one but the settings (no web access).

- Once one exists, a bare `xcluster` (terminal or window) asks **which one** before anything starts: the main one first and preselected (`Enter`), then each independent one (`1`-`9`) with its folder, running or stopped, autonomous mode and last use, then `n` a new one; `d` deletes a stopped one. With only the main one, nothing is asked.
- `[ui] start_instance` (settings page, *Start: which instance*): `ask` (default), `main` (never asked), `last` (the one opened last). `[ui] start_menu = false` asks nothing either.
- `xcluster --instance <name>` (or `main`) goes straight to that one, for the headless commands too (`xcluster list --instance studio`). The service, scripts, `serve` and a start without terminal never ask and use the main one.
- From a running interface: palette (`Ctrl+K`), *Switch instance*; what runs on the one you leave goes on in background.

## Supervisor {#supervisor}

`xcluster --supervisor` (or `s` in the start menu) shows every xcluster of this computer at a glance: the main one and each independent instance, running or stopped with sessions kept. Each one shows its version, its sessions counted by state (working, idle, waiting for you, background, queued, errors), its web access and its update; `F2` adds the details (every session with its state, queued prompts, agents, ♨, model).

- `Enter` a popup of what to do with it (open, update, force, stop, start; the risky ones asked again); `u` / `U` update one / all; `f` / `F` force; `s` / `S` stop / start; `w` its web access; `F9` its web settings and devices; `P` the performance of the computer (CPU, RAM, GPU / VRAM, disk); `F1` the keys; `D` its devices (tick, kick, ban, unban, untrust, allow); `c` or a click copies the code; a mouse drag copies what it selects; `q` / `Ctrl+C` quit.
- Faces like a session's (`>_<` working, `•_• !` waits for you, `-_-` idle, `z_z` stopped), `◆` main / `◇` independent; below, **the other agents of the computer** (Claude Code, Codex, OpenCode, Qwen, Gemini, Aider, Ollama in their own terminals), a coloured dot for their state; Enter opens one in xcluster as a copy.
- A device asking to use its web access pops up at once; its web access closes when the supervisor quits (or crashes); stopping a xcluster never closes the supervisor.
- It runs a newer binary again by itself as soon as it is installed.
- **Its web access** is a core of its own on `[web] supervisor_port` (8788): the page and the app connected to it show the supervisor (cards, Details, Update / Force / Stop / Start, Update all / Force all) instead of sessions; its actions are accepted from that access only.
- The window (`--supervisor -g`) shows the same list as a tree with its buttons.

## Headless {#headless}

`xcluster serve` runs the core without any interface. Everything is then driven by the headless commands (`list`, `send`, `spawn`, `allow`, `task`, `schedule`, `web`... with `--rtk` for a compact output made for an AI, `--json` raw) and by the MCP server. See the [protocol](page:protocol).
