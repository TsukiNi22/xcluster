+++
title = "Settings"
summary = "The settings page, config.toml, dangerous values, protected settings, the Services tab and searching a setting."
section = "guide"
order = 60
keywords = "overview change notes told restart behind profiles profils sync shared partagés settings config.toml f9 dangerous protected services service systemd search profiles providers styles context window compact keep warm wake-up"
+++

## The settings page {#page}

`F9` (or the palette, *Settings*; the ⚙ of the web page) opens a page like a BIOS setup: one tab per section (Interface, Agent, Commands, Global session, Sessions, Voice, Keys, Web, Attachments, Notifications, Orchestrator, Services...), the help of the selected option on the right.

- Terminal: `↑↓` select, `←→` or `Enter` change a choice, toggle or number, `Enter` edits a text, `Tab` / `Shift+Tab` change section, `Ctrl+S` saves (the page stays), `F10` saves and leaves, `Esc` leaves (unsaved changes: *Save the changes?*). `*` marks the changed ones. A popup opened from the page (a line in full, the code mode, the key of a provider) shows over it, and `Esc` comes back to the same tab and the same line.
- Changes are written in `config.toml` (only the values, its comments kept) and reloaded live. Options marked *applied at the next start* need a restart. Every option is listed in the [settings reference](page:settings-reference), and its default in the [configuration reference](page:config-reference).
- Profiles (`[profiles.<name>]`), own providers (`[providers.<name>]`) and own styles (`[styles.<name>]`) stay in the file.

## Searching a setting {#search}

`/` or `Ctrl+F` in the page, or `setting:` in the palette. The match is typo tolerant and on the name far before the description, and tells where it matched. The *Overview* and *Debug* pages are left out: their lines are the settings of the other pages again, or no setting. The documentation search at the top of every docs page covers the same settings, tools and keys.

## Dangerous values {#danger}

A yellow **⚠** marks each setting that can be dangerous and its name turns **red** while its value is the dangerous one: `bypassPermissions` for new sessions or the global session, `allow_bypass`, `bypass_to_global`, `extra_args` that skip permissions, the web access without approval, open to the Internet (`remote = router`), its shell, plain http, an added MCP server. Changing one asks nothing; the save lists them with their warnings in one popup. `:set` needs `:set!` for them and the control socket / MCP refuse without `confirmed`.

## Protected settings {#protected}

The global session can change most settings (`settings_set`) but never the **protected** ones: the web opened wider, the permissions of the agents, the programs run as you (`commands.*`, editors, viewers), the limits and the model policy, the plugin sources, the MCP servers and [who gets them](page:callbacks-mcp#shared) (`[mcp] shared`), the [image generation](page:images) (`[images]`), the [sub-globals](page:sub-global#setting) (`[global] leads`, `max_leads`). It asks you, and you change them here. The list is in [Security](page:security#global).

## What a setting needs {#needs}

What is missing for a setting is told in red on its right (`✗ ...`): a program not found (editor, viewer, agent), `upnpc` for `remote = router`, `tailscale` not connected. When a package installs it, `[i]` / *Install...* does it (the terminal asks `sudo`, the window and the web page use the password window of the desktop).

## The Services tab {#service}

One card per sub service, with its state and buttons:

- **Service (systemd)**: the wake phrase while xcluster is closed (`xcluster service setup | enable | disable | start | stop | restart | status | logs | remove`). The unit `~/.config/systemd/user/xcluster.service` is started with the graphical session; what it opens is *Interface > Front-end* (a window, else a terminal).
- **Web access**: state, address, code, whether the outside is reached; open / close, new code.
- **Core**: pid, version and build, who started it, its interfaces by kind, sessions working, how long it will stay in the background; restart, stop all.
- **Voice**, **MCP servers**, **Outside (router / tailscale)**.
- **Keep after logout** / **Stop at logout** (3.5.0): `loginctl enable-linger` (the password asked in a window), so the core keeps running once you log out.

## Profiles {#profiles}

Every xcluster of the computer shares `config.toml` and reads it again when it changes: a setting changed anywhere is changed everywhere. **Settings > Profiles** keeps named copies of every setting: *Save the settings of now as…* (any name), then on each profile **Apply** (the settings before kept: *Undo the last apply*), **Save the settings of now into it**, **Rename…**, **Note…**, **Archive** / **Unarchive**, **Delete** (the trash for 7 days: *Restore* or *Delete for good*, then gone). The same cards in the terminal, the window, the page and the app.

## Accounts and limits {#accounts}

*Accounts & limits* lists every provider with its state (a key stored, a login done, or what is missing). `xcluster auth login <provider>` asks a key without echo and stores it in the keyring (`secret-tool`) or `credentials.json` (`0600`), never in `config.toml`. The **limits** cap what sessions may spend together per day, week and month (`[limits]`), counted for API keys only (`scope = keys`) or everything, with *Block at the limit* and *Warn at* a share.

## Plugins and skills {#plugins}

The **Plugins** page (`/plugins`, the palette *Plugins*, in every interface) lists the **sources** first - a repository, a folder, a `.zip` - each with what it offers, has installed and has on, its last sync and its last commit (or its date). A source opened shows its offer as a **checklist**: tick several (or all), then install, remove, turn on or off the ticked ones at once. Each source can be synced now, installed or removed whole, turned off (every item of it off, kept installed) and on again, have its **auto sync** turned off (pulled by hand only), or be dropped. *Sync all* pulls every source; `[plugins] sync_hours` (24) is how often the auto ones are pulled. The settings page keeps only the sources and that period. A source's code runs as you: add only sources you trust.

**The skills of the sessions.** Every session lists, reads, checks (the Agent Skills format), audits and creates skills with MCP tools of xcluster (`skill_list`, `skill_read`, `skill_check`, `skill_audit`, `skill_create`); changing a file (`skill_write`), installing one from a folder, a `.zip` or a repository (`skill_install`) or removing one (`skill_remove`, to xcluster's trash) asks you first - Allow / Deny beside the diff or the audit. The audit reads each line of the skill (a script downloaded and run, a tree removed, root, keys sent out, a `SKILL.md` telling the agent to hide something...), its permissions and its integrity (changed outside xcluster) and says `danger`, `review` or `clean`. They live in `[plugins] skills_dir` (`<data>/skills`) and are linked for the agents of `[plugins] skill_links` (Claude Code and Codex by default; opencode, Qwen, Gemini, `~/.agents/skills` or a folder): *Settings > Plugins* shows both settings and a row per skill with its check and its audit.

## Context and keep warm {#context}

- **Compaction, by type of session** (its own page of the settings): the context a session holds at most; past it the conversation is compacted (Claude Code `CLAUDE_CODE_AUTO_COMPACT_WINDOW`). Smaller: each step costs less but the session forgets sooner; bigger: the reverse. Each choice shows the average context and the compactions of the last 7 days of its type.

| Type | Setting | Default |
|---|---|---|
| Root global session | `[global] context` | `auto` |
| Other globals | `[compaction] global` | same as sub-session |
| Sub-globals | `[compaction] sub_global` | same as sub-session |
| Sub-sessions | `[sessions] context` | `auto` |
| One-shot sessions | `[compaction] one_shot` | same as sub-session |
| Annex (scratch) sessions | `[compaction] annex` | same as sub-session |

  A size is `auto` (the window of the model) or any value from `100k` to `1M` (`180k`, `500000`); a size over the window of the model is kept at the window, told once. Over the type, three lists of `name=size`: `by_label` (category or tag), `by_project` (folder name, or a path and what is under it), `by_model` (provider, model or family: `opus=400k`; the model chosen for the session, not the default of the agent); the first entry that matches wins.

  The most precise rule wins: **set on the session** (`session_spawn` `context`, `/context 200k`, Ctrl+K, MCP `session_set_context`) > category / tag > project > model > type > default. The size is shown with its reason (`200k, from: sub-session`) in the context panel, `/context` and the session info. `/context default` goes back to the settings.

  Any size of the range can be typed: the settings fields, or *Custom...* in the `Ctrl+K` list (min and max shown; a wrong value is told with them and kept to correct, nothing saved). `/autocompact <size>` does the same as `/context <size>` while xcluster sets the size (Claude Code refuses its own command then); alone, it opens the list, in the terminal, the window and the web page. At `auto` it stays the command of Claude Code.

  A change reaches the open sessions without a new conversation: once a session is idle and none of its background tasks is running, its agent starts again on the same conversation (its prompt cache kept). A setting never compacts a session by itself: one holding more than the new size **waits**, and takes it once it holds less (`/clear`, a compaction) or when asked there (`/context <size>`, `/autocompact <size>`, `/update session`), compacted then. A promoted or demoted session takes the size of its new type. Only Claude Code sessions.
- **Workflows of the model** (`[agent] workflow`, off by default, under the orchestration mode): the multi-agent workflows of the model itself, when it has them (Claude Code: its `Workflow` tool, ultracode; dozens of agents, a lot of tokens). Off: never, the tool is taken away from it. On: allowed and asked, it uses them on a big task. For the sessions started from then on.
- **Keep warm** (`[sessions] keep_warm`: `off`, `chosen`, `all`, `background`): an idle session woken up a little before its prompt cache expires (`keep_warm_margin`), counted from the **last request** of its agent, so a session taken back (Esc) stays warm. A wake-up never piles up: when the last prompt is still a wake-up, it is taken back first and the same prompt sent again on the same cached prefix (one in the conversation at most). A wake-up is silent: no notification (desktop, page, app), sound, face nor notice. Its background running (shells / agents) changes nothing: an idle session waiting on a long compilation is woken up like any other (the `background` mode keeps warm only those). The sessions marked (`/keepwarm`) stay marked over a restart or an update, and the wake-ups go on while an update waits (jobs, an agent that can not be handed over). The cache counts from the last request the agent answered: a wake-up that failed is tried again until it really expires, and a refused wake-up, an expired cache or the `keep_warm_hours` stop are told in a notice (debug topic `keepwarm`). A wake-up never takes back the previous one while the background of the session runs: that would restart its agent and stop its background. A wake-up stays in the conversation (its cache untouched) but shows as one dim line *♨ kept warm*: its answer hidden, never read as the session's answer. Cooled down (the PC asleep, the core down, a wake-up failed): kept warm again by itself from its next turn, never a `/keepwarm` by hand. Kept warm `keep_warm_hours` after the last real turn (a prompt, a task or monitor that woke it, a take-back, `/keepwarm`; 0: never stops): past it the session is no longer kept warm and its ♨ goes away, told once in a notice; its next turn warms it again by itself.
- **Keep warm: cache life** (`[sessions] keep_warm_ttl`, shown once keep warm is on): the cache the wake-ups follow. `5` (the default): about 14 wake-ups an hour, safe with any cache. `60`: one an hour, needs the 1 h cache (a subscription); in usage overage the cache falls back to 5 min, the wake-up then comes too late and costs a cold reload. `auto`: the cache each session's turns really write (their usage: `ephemeral_5m` / `ephemeral_1h` tokens), 5 until seen. An old number is read as the nearest of 5 / 60.

## Helper chat {#helper}

`[helper] model` is the model of the [helper chat](page:prompt-editing#helper) (a prompt starting with `?`): empty, the one of the chat about a question (`[sessions] chat_model`), else a small one (haiku for Anthropic, else the model of the session looked at); `/model` in the chat sets another one for it. `[keys] helper` (`Alt+C`) opens it. The same model rewrites a prompt asked to be [improved](page:prompt-editing#improve) (`[keys] improve`, `Alt+I`).

## Overview and the changes told to the sessions {#overview}

A setting that changes what an agent does (model policy, orchestration, work method, questions, rights of the sub-sessions, MCP servers, system prompts and their files...) changed anywhere - this page, `config.toml`, the global session - is **told to each session it concerns**: a hidden note with its next prompt, or at the next step of a turn running, with the regenerated part of its system prompt. The global session is never told its own change.

- **Tell the sessions of a change** (`[agent] change_notes`): `hidden` (default), `line` (one dim *⚙ told: ...* line in the transcript) or `full` (the note itself).
- **Global session: dispatch reminder** (`[agent] delegate_reminder`): `both` (default), `prompt`, `work` or `off` - see [the global session](page:global-session#dispatch).
- A change is applied as soon as it costs nothing. What would cost tokens now **waits** (the session is *behind*): new tools while its prompt cache is warm, a compaction size under what it holds. It is taken by itself once free (cache expired, `/clear`, compaction). Settings > Overview shows *applied to N, waiting in M (~X tokens now)*.
- Apply now: **Restart the sessions behind** (Overview), `/update session` (this one), `/update sessions` (all concerned), the same two in `Ctrl+K`, MCP `session_update`. Over `[sessions] update_ask_tokens` (100000), `/update sessions` first tells the cost: run it again within 2 min to apply. `/update` alone still installs the newer xcluster.
- A system prompt stays the one the conversation started with until its next compaction (Claude Code keeps it on resume): the change is told in the note meanwhile.
- The **Overview** page (at the end with *Debug*, their tabs on a line of their own) gathers these settings by theme with their value and their default when it differs (`✱`): Enter or a click opens the setting on its page. Below, the state of each session (up to date, a note waiting, behind) and the last notes given, in full.
- **At a glance** (3.8.0): the page opens on tiles - the settings gathered, how many differ from their default, the sessions behind, those with a note waiting, the notes given (warn colour when not zero). Each theme is a card; each session shows its state as a badge. The *Code mode* page opens the same way (calls, scripts, tokens and cost saved, failures) and *Debug* shows its showcases as a grid of buttons.

## Automatic savings {#savings}

Each on by default; they lower the tokens a session re-reads without changing what it does.

- **Poll hint** (`[agent] poll_hint`): a `sleep` over 20 s or a `while` / `until` loop waiting in a command answered by one line of advice (`run_in_background`, one Monitor), once in 10 minutes a session.
- **rtk hook** (`[agent] rtk_hook`): rtk installed and not already hooked by you, the commands of a session go through `rtk hook claude` (compact outputs); not in the `auto` mode, whose classifier refuses a rewritten command.
- **Lean sub-sessions** (`[agent] lean_profile`, `lean_deny`): a sub-session goes without `ListAgents`, `SendFeedback`, `Artifact`, `ScheduleWakeup`, and sees the skills of other kinds of projects (Roblox, media, C++, Python) by their name only.
- **Connectors of the sub-sessions** (`[agent] sub_connectors`, off): a sub-session gets no claude.ai connector unless given some (`session_spawn connectors`, `session_connectors`).
- **Task list and code mode nudges** (`[agent] list_reminder`, `code_nudge`): 15 tool calls with no task list, a list untouched for 10 calls, or the 3rd call of xcluster's tools one by one: one hidden line at the next step, once a turn. The lists show a list's `done/total`, in the warning colour when it is stale.
- **Context of a sub-session** (`[agent] task_tools`, `sub_bash_max`, `sub_short_skills`): see [sub-sessions](page:sub-sessions#lean).
- **Aliases** (*Settings > Aliases*): each alias of your shell with its value, its category (dangerous, replaces a command, shortcut) and what agents do with it: kept, bypassed (`command <name>`), refused or undecided. `[agent] alias_rights` says who decides an undecided one: the sessions (`undecided`), they propose and you decide (`ask`), you alone (`off`).
- **Answers relayed** (`[agent] report_rule`, `relay_batch`, `replies_wait`): see [the global session](page:global-session#relay).
- **Compact while waiting** (`[agent] compact_wait`, off): a session waiting on its background with its context over half full is compacted, so its wake-up re-reads less.
- **Heavy commands queued** (`[orchestrator] heavy_shims`): see [the orchestrator](page:orchestrator#shims).

## Code mode {#code-mode}

The **Code mode** page (with *Overview* and *Debug*) gathers what the code modes do with the MCP servers - see [Code mode](page:callbacks-mcp#code-routes):

- **Stats**, for a **period** (`[mcp] code_stats_period`: `1d`, `7d` by default, `30d`, `all`): xcluster's own code mode (its scripts, what they saved, the heavy turns, each tool; Enter: the whole profile) and the **code-mode skill** (`~/.claude/skills/code-mode`, every Claude Code session of this computer): calls through scripts, single, direct, the tokens saved, then **by server** and **by profile**.
- **Skill** settings, written in its own `config.json`: the **priority** (`tokens` / `cost`), the **sandbox**, its hooks' **reminder after** N direct calls and **compress over** N tokens (`0`: the preset of the priority).
- **Route** of the custom servers: one for all (`[mcp] code_default`) and one per server (`[mcp_sources]`): `auto`, `internal`, `external`, `direct`. A profile's `mode:` wins, then the server's route, then the global one.
- The **profiles** (notes per kind of server): their header, their stats, the whole text on Enter. A session writes one with its tool `code_profile_write`.

## Tools and skills {#tools}

The **Tools** page (with *Code mode*, *Overview* and *Debug*) lists every MCP tool and skill the claude sessions were given (seen at their start, kept in `<data>/tools-catalog.json`): a line per server, then its tools, then the skills, each with its calls over the period, a tag (`new`, `useless`, `rare`, `normal`, `often`) and its state now.

- A **state** per line, kept in `~/.config/xcluster/tools.json`: `on` (given), `off` (refused to every session), `manual` (hidden from the model, given for one turn when the prompt names it: a tool by its name, a connector by its name, a skill by `/name`), `auto` (the mode decides). A server's state covers its tools; a server of more than 40 tools lists only the ones used, named or set.
- Applied **live**: each claude agent running gets the change within 5 s (`apply_flag_settings`: `permissions.deny`, `skillOverrides`), no restart; a new session starts with it.
- **Mode** (`[tools] mode`): `manual` (default: only what you set) or `auto`: once the stats hold `min_history_days`, a line left on auto with fewer calls than `hide_below` over `period_days` and never named goes `manual`, back `on` once a prompt names it. Never the tools the system prompts of xcluster name, nor `ask`. Tags: `rare_below`, `often_from`.
- **Rotation** (3.5.0): a line hidden by auto comes back on trial after `back_unused_days` (7, unused) or `back_rare_days` (14, rare); after `period_days` it is judged again on its trial calls only (kept in `<data>/tools-rotation.json`).

### Duplicate skills {#duplicates}

A skill installed twice (a personal one in `~/.claude/skills` and the same name in a plugin, or in two plugins) is listed twice to every agent. The **Tools** page tags those lines `duplicate (identical)` or `duplicate (different)` (same `SKILL.md` or not, links followed); the settings search finds them by `duplicate`.

- **Duplicate · &lt;skill&gt;**: each copy with where it comes from, its uses and the tokens of its line; choose the copy to keep, or `both`. Identical copies: the personal one is recommended and chosen. Different ones: `both` until you choose.
- **Duplicate copies**: `on` (default) lists everything; `off` turns off the copies not kept. Its text previews what goes, the tokens saved in each session and what stays. Nothing is deleted; `on` puts everything back. Yours to change only (not an agent).
- A personal copy is turned off at once. Claude Code cannot hide **one** skill of a plugin (`skillOverrides` leaves plugin skills out): a whole plugin is switched off for the agents of xcluster (`enabledPlugins`, your own settings untouched), at their next start (*Overview > Restart*), only when every skill of it is kept elsewhere and it holds nothing else (hooks, agents, commands, MCP). Else the page says why the copy stays.
- A state set by hand on a line wins.

## Debug and the showcase {#debug}

*Debug* has a **showcase** that shows for real everything xcluster can draw (display blocks, question and permission popups, questions in categories, session states, progress and failure popups, notifications) in a session of its own whose agent is never asked anything: nothing is spent.

Below it, a **soundboard**: each sound of the notifications (*a turn done*, *a job done*, *for you*, *a problem*, *ready*) and all of them in a row, played on the computer of the core whatever *With a sound* says. The settings stay open, from any interface.

## Autonomous mode {#autonome}

For when you leave (3.9.0): the sessions go on and what they ask is decided for you. Start it with `/autonome` or *Autonomous mode* in Ctrl+K: a popup asks how long and each option below (declined: not started). `/autonome now` starts with the settings, `/autonome key=value` with those (a window with `for=8h` or `until=07:30`). `/autonome every=23:00-08:00 nights=5` (or the popup's *every night*) makes a [schedule](page:tasks-schedules) each night. You can also ask the global session ("I'm leaving": it asks you the options first, then calls its `autonome` tool). With `[autonome] idle_minutes` (60) it turns itself on after so long without a prompt of yours while sessions still work. It covers every session: the global, the sub-globals, the sub-sessions and the annex ones.

In that popup the option of your setting is marked `(default)` and preselected: Enter straight through keeps your settings. A free text typed on *Other* ("refuse everything but the models") is read by the session of the popup, or by the global session (`Ctrl+G` in the terminal, *Read by* elsewhere; `[agent] interpret_by`): it gives back values only, they are preselected with the line "interpreted from: ...", and nothing is applied before you confirm.

| Option | Choices (default first) | What it does |
|---|---|---|
| `permissions` | `global`, `deny`, `allow`, `auto` | the global session judges / refused with "user away" / all allowed / the auto mode of Claude Code |
| `models` | `deny`, `allow`, `global` | a costlier model or effort the global session asks |
| `questions` | `later`, `recommended`, `global`, `mixed` | the recommended option as a hypothesis listed at the return / the same unlisted / the global answers / the global answers what it can |
| `global_questions` | `wait`, `answer` | the global session's own questions wait for you, or take their recommended option |
| `retries` | `0` (no limit) | a stopped session started again after 30 s, then twice longer each time (30 min at most) |

The global session is told how to run it: be critical of what it answers for you (check the proof, send a weak result back), manage alone until the end with the safe, reversible choice and a list of its decisions, leave to you what destroys or goes outside your rules, and when the mode ends if known. With `silent_minutes` (10, 0: off) an agent with no event at all for that long is stopped and started again on its conversation, within `retries`.

**A blocked turn.** Messages waiting behind a turn with no sign of life for `[sessions] stall_minutes` (10, 0: never) are told why, then one recovery: an open question or request is put on later (pending list), a silent turn is interrupted once and the next message sent with that note (a second time: `/kill-session` is offered). A compaction or a running tool is never cut; an interrupt asked during a compaction is sent once it is over. Permission requests go first in the queue. In the autonomous mode the same limit applies to what waits for the global session: not decided in time, it goes to the pending list.

A question or a permission the mode leaves to you goes to the [pending list](page:permissions-models#later): nothing waits on it, and they are all shown again when the mode ends.

While it is on, every screen (terminal, window, web page, phone) is locked under its dashboard: its options in a line, the counters (allowed, denied, answered, given to the global, waiting, retries), each session with its state and tokens, the last decisions. Nothing behind it is reached. Quit is asked twice (terminal: `q` then `y`); then the recap: what was allowed or denied, the hypotheses taken, the tokens spent. At the end of its window nothing more is decided but it stays locked until you quit. Every decision is logged with its rule; the state survives a restart of the core.

**While it is on** only a real block notifies you (window over, all the work done, a question waiting for you) and your own reminders: on the phone when one reads the notices, else on the desktop. With `questions = mixed` the global session leaves a product choice, or one that cannot be undone, to you: it waits in its popup and is listed in the recap. Outside the mode, *Global answers* (`Ctrl+G`) on a popup of the global session's own questions lets it choose itself and say which. The popups of xcluster itself (this one, a costly model) are yours: no session answers them.

## Tips {#tips}

With [ui] `tips` (on by default, Settings > Notifications > *Tips*), xcluster tells you once about a `/command` or a palette action you never used in the last 90 days: one tip an hour at most, only while you type prompts, never in the autonomous mode. The tips already shown are kept in `<data>/tips.json`.

## Language and the translated view {#language}

The Settings > *Language* page ([language] in `config.toml`) sets the language of the answers and the translated view.

| Setting | Default | Effect |
|---|---|---|
| `answers` | `english` | `english`: every session answers in telegraphic English (fewer tokens); `user`: in your language |
| `view` | `hybrid` | the translation policy: `off`, `local` (a local engine), `model` (a small model), `hybrid` (the engine at once, then the model on what you read), `fallback` (the model only where the engine failed) |
| `target` | `fr` | the language you read; the local engines know French only |
| `engine` | `bergamot` | `bergamot`, `opus-base`, `opus-big`, `argos`, `nllb-600m` |
| `model`, `daily_cap_usd` | `haiku`, `0.5` | the model of the view (`haiku`, `sonnet`, `opus`) and its daily spending cap |
| `mt_dir` | `<data>/mt` | the folder of the engines (`models/`, `venv/`, `venv310/`) |
| `translate_*` | on | the parts translated: answers, titles, popups, reports |
| `in_terminal`, `in_window`, `in_web` | on | the interfaces that show the translated view |
| `prompts`, `prompt_engine` | off, `local` | your prompts sent in English to the model |

A translated text carries a tag `(translated en→fr)`. In the window and the page, click it to see the original; in the terminal, Ctrl+K > *Original*. Code, paths, numbers and tables are never translated. The translations are kept in `<data>/translations.json`.

### Glossary {#glossary}

No engine translates the words of the glossary on its own: the same list applies to every local engine and to the model, to answers shown and to your prompts translated.

| Entry | Effect |
|---|---|
| `sub-global` | kept as it is |
| `parser = analyseur` | written this way in French, and back in your prompts |
| `tree = arborescence (f)` | feminine: the article before it agreed |
| `-session` | a shipped term removed |

- Shipped: the words of xcluster, the xsuite apps, common developer terms.
- Added by itself: names of the open sessions, projects, categories, tags, providers, models. A name that is an ordinary word is kept only next to `session`, `project`, `category`, `tag`, `provider` or `model`.
- Yours: `[language] glossary` (Settings > *Language*, or `config.toml`), over the shipped ones; read without a restart.
- Whole words only, any case, hyphen or space alike, English plural included; flags `(f)`, `(exact)`, `(fr2en)`.
- A sentence whose terms the engine breaks is translated again and repaired, else shown in English: never a broken word.
- A changed entry translates again only the texts that hold its term.

A **report** (a `.md` file a session shows) gets a translated copy once all its paragraphs are known: *(translated en→fr)* under the file opens it (a click in the terminal, a link in the window, a button in the web page). The copies are kept in `<data>/translations/`.
