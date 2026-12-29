+++
title = "Layouts"
summary = "List, grid, tabs and hub: how sessions are laid out in each interface and how to move between them."
section = "concepts"
order = 140
keywords = "layout list grid tabs hub board tree f2 layout panels grid_open navigation"
+++

`[ui] layout` (settings, `F2`, `--layout`, the palette) chooses how sessions are shown: `list`, `grid`, `tabs` or `hub`. The terminal shows `list` or `grid`; `tabs` is for the window and the web page.

## List {#list}

The session list on the left with the active conversation and its **panels** on the right: tokens (last prompt, current, total), context (used / window; with Claude Code, like its `/context`: the real window and the auto-compact threshold, a bar coloured by part - system prompt, tools, MCP, memory files, skills, messages - with the free room and the room kept for the compaction, each part with its tokens; asked by a control request at its start, while a turn runs (every 15 s at most), after a compaction and after each turn, nothing written in the conversation, what came since counted in *Messages* (`~`) so the parts always add up to the total), the context and the current tokens growing **in real time** while a turn streams (the prompt, the output and the results of the tools guessed at ~4 characters a token, marked `~`, replaced by the real ones as soon as the API tells them), cost (session, the turn running guessed from its tokens (`this turn ~$0.04`, split live into input, output, cache write and cache read since 3.5.0), last turn, budget, 5 h / 7 d limits with the time left before their reset: `5h limit (4h40m)`, `7d limit (3d5h)`, `(40m12s)` under an hour), usage (the vendor: today, 7 days, lifetime, the account windows), skills, git (branch, graph), diff, tools (timeline), files (modified). Panels are a view preference of a **kind** of session (global, sub-global, sub-session, annex): toggled from the palette on one session, every session of its kind follows, live in every interface (the pinned item folded too); `[ui] panels` sets them for a kind never changed yet. The list keeps the **Tasks** entry on top and the session shown whole in view. When its pane is too short, idle sessions are first drawn on one line, then every other one but the shown; what still does not fit scrolls (wheel, page keys) under `↑ n more` / `↓ n more` marks, clickable, coloured when a hidden session waits on you, failed or works.

**Tokens on a subscription** (3.6.0): every token count of a session reads `144k (52k / 3%)` - the raw tokens, then the weighted tokens (each kind at the API price of its model, counted as input tokens at $4 / M: an estimate, the real weights of the limits of a plan are not published) and the share of the window the session spent, measured from the account's own % and the transcripts of the window. Narrow places (the side list) keep the % only: `144k (3%)`; an API key shows the raw count alone. The **burn rate** (`[ui] burn_rate`, on) says how fast the account's own readings of a window move (never the token counts), over `burn_minutes` (30), longer while they moved little: `5h 7.5-10%/h, out 20:45-21:58 (reset 23:00) · 7d measuring…` (a range when uncertain; *measuring…* while too little was read, *idle* when nothing moves, *lasts until its reset* when the window resets first; `~$0.80/h, ~$19/day` on an API key) in the Cost panels, `/usage` and the header of the web page, which also shows the cost of the running turn by part (input, output, cache), live. In the panels the burn rate takes short rows per window (`burn 7d`, `out`, `reset`; `lasts` when the reset comes first), a time of another day told with its day; a value too long for its row goes on the next one.

**Live numbers** (3.22.1): every count and cost moves while a turn runs, at each request of the agent: the session list, the header, the panels, `/info`, `/cost`, `/stats`, the web page and the tools of xcluster. Totals, turns and session cost are the finished turns plus the running one; what is guessed (a text being written, a cost before the agent tells it, the share of the account since its last report) is marked `~` and replaced by the exact value. A provider which tells its usage at the end of a turn only reads *not told yet*.

**Token settings** (3.7.0): `[ui] tokens_format` picks `both` (the default), `raw` (`144k (3%)`) or `weighted` (`~52k (3%)`); `[ui] tokens_window` takes the % of the 5 h window (`5h`) or of the week (`7d`). The count is live: the turn running is added while it streams (`~` guessed from its text until the API tells the real one). Hovering a count (window list, web header, stats page) gives the exact numbers and both windows: `104,000 tokens · weighted 14,000 · 2.0% of a 5 h window · 0.2% of the week`.

**Which window, which tokens** (3.21.3): the % is what the session spent **inside the current window** (its turns since the window opened, not its total since it was made). `tokens_window` is followed while the account reports that window: absent, past its reset or too fresh with nothing measured before, another live one stands in (5 h, 7 d, 7 d of a model) and is named beside the % (`2.9% 7d`), the settings row saying why; no live window, an API key or another provider: no %. Each window has one value, the newest read (the account or a turn), shown with its age past 15 minutes. A total restored from an older state without its kinds shows no weighted count. The share code mode saved is `saved / (saved + kept in context)`, 0 to 100 %.

**What each number counts** (3.21.4): "tokens" are input, cache written and output; what is read again from the cache is told apart (`cache_read`, `all_tokens`). The totals read from the transcripts of Claude Code count **answers** of the model (several in one turn); xcluster's own ledger counts **turns**. "last 7 days" is rolling; the 7 d window is the week of the subscription. Costs are API prices (each model has its cache read price), not billed by a subscription; the cost of a resumed agent counts its conversation once. A value not known (older state) shows `-`.

**Rows of the list** (3.21.5): name, task list (`✓9/15`), tokens and the waiting badge `[1]` never touch. Too narrow: the percentage is shortened, then the tasks move to the second line, then the name ends with `…`; a number is never cut.

**Narrow terminal** (3.24.3): under about 108 columns the side panels are hidden so that the answer keeps its width.

**Usage rows** (3.24.3): each row of `/usage` names its period, this instance comes first, a share split between several is marked `~`, a reached limit says when it is back, and a job has no ETA until one of its class has finished. The percentages of the account keep their decimals on every surface, above 100 % too; its extra usage, counted in cents, is shown in money (`$23.31 / $50.00`).

**Usage by account** (3.10.0): each turn is tagged with the account Claude Code is logged in with then (`~/.claude.json`); `/usage` and the `usage` tool tell each account apart (today, 7 days, lifetime, the active one first), how this computer is logged in (a subscription, an API key, not logged in), and a window used past its limit as `0% (over by 12%)` (`overage_percent`; `used_percent` held to 100). A switch of login is told once and its windows are read again.

## Grid {#grid}

Every session is a cell with its state, model and folder; the cells keep a minimum size (38 x 8) and rows that do not fit scroll (`rows 1-3 of 5`). On an **empty prompt** the arrows move between cells (up / down keep the column, left / right turn inside the row); with a prompt being written they edit it and `Alt+arrows` always move. `Shift+Enter` or `Alt+O` (`grid_open`) opens the focused session in the list layout. `Ctrl+B` then an arrow, and `Alt+PageUp` / `PageDown`, `Alt+Home` / `End` also navigate.

## Tabs and hub {#tabs}

`tabs` (window, web page) puts one tab per session. In the web page the views are *Chat*, *Grid* (a card per session with a message field), *Board* (your dashboard of tiles moved by drag and drop, sized S / M / L, kept in the browser), *Hub* (a graph: see [the taxonomy](page:taxonomy#graph)) and *Tree* (sessions by project folder). On a phone the views are a tab bar.

## Navigation {#navigation}

`Ctrl+N` / `Alt+P` next / previous, `Alt+1`..`Alt+9` session N, `Alt+arrows` and `Ctrl+B`-arrows by side, `Alt+G` the graph. The list and the grid scroll to keep the session in view. See [Keys](page:keys-reference).
