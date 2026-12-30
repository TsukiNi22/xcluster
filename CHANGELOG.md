# Changelog
All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

| Scope | Content |
| ----- | ------- |
| `In Progress` | Work that hasn't been completed yet (typically listed under [pre-release]) |
| `Added`       | New features, files, or sections introduced in this release |
| `Removed`     | Existing features, files, or sections that have been deleted |
| `Changed`     | Existing features or sections that were modified (behavior, structure, or content) |
| `Fixed`       | Bugs or issues that have been resolved |

> [!NOTE]
> The `(unofficial)` version are sub-versions (typically fixes) that don't have associated tag.
> A package built at this version is not guaranteed!

---

## v3.24.3 - 2026-12-29

The 3.24 release: the entries of v3.24.0 to v3.24.2 below are part of it.

### Added
- The reply of a sub-session says what its task list still owes (items left open or removed before done, by name; nothing when all is done); the global session compares it with proofs before telling you something is finished.
- A call of an unknown MCP tool gets the near names with their arguments, a failed call the arguments of the tool; a session is told which tools the tool manager hides from it.

### Changed
- `/usage`: each row names its period, this instance comes first, a share split between several is marked `~`, a reached limit says when it is back, a job has no ETA until one of its class has finished.
- The percentages of the account keep their decimals on every surface, above 100 % too.
- A narrow terminal (under about 108 columns) hides the side panels so that the answer keeps its width.
- `Alt+Q` only puts aside a question you are working on.

### Fixed
- The idle terminal was woken 66 times a second by the animation timer of its drawing library: now only when something moves, and a screen which does not change is drawn half as often (less processor, less battery).
- The terminal no longer reads a big card (its pictures) again every 3 seconds while idle, nor, in the translated view, at every frame.
- Terminal: after `Ctrl+U` / `Ctrl+K` on nothing left to delete (or `Shift`+arrow at an edge), the first letter typed was replaced by the second one.
- Codex: each turn counted the whole conversation again (Codex tells the total of the thread), after a restart too.
- A request allowed after a restart was lost when its agent was not started yet.
- The extra usage of the account was shown 100 times too high: the account counts it in cents (`$23.31 / $50.00`).
- What is written in a question (chat, message to its session) is kept when the question is put aside.
- A prompt sent from the web page or the phone app is kept until the server confirms it (given back with its files otherwise), sent and drawn whole: after a code fence, past 30000 bytes, with region flags, over the size limit (said).
- Ctrl+K: typing `compact:` in a search ended the program; a search never fails and a task of the screen which fails no longer stops the interface.
- MCP tools no longer vanish when the core is away or starting again; refusals say why and who can change them.
- Helper window (Alt+C): the answer shows as it is written with its state and time, `Esc` / `Ctrl+C` or `Stop` stop it, errors are told, the view stays where you read.
- Autonomous mode: one message per request to the session which decides.
- A restart no longer reads a kept reply after it is gone; builds on Arch Linux.
- A session no longer stays stuck while its agent is started again (model, effort, context, folder, `/clear`, close) when a process left running, or another program started at the same moment, held the outputs of the old agent.
- A long transcript of big entries no longer stays on “loading…” on a slow computer: its older entries are read once, not again every 3 seconds while the first read runs.
- The session list of the terminal no longer stays out of date when a session changes while the list is being drawn.
- Android app: the status and navigation bars are dark on the (dark) connect screen of a phone in its light theme.
- Narrow terminal (80 columns and under): the session header drops whole fields instead of squeezing all of them, the settings keep their labels (help under the list when very narrow), “Map this computer?” keeps its buttons in sight.

## v3.24.2 (unofficial) - 2026-12-25

### Added

- Setting `[agent] task_tools`: the task list tools for all sessions (default) or for the global and sub-global ones only.
- Setting `[agent] sub_short_skills` (off): half the room for the skill list of a sub-session.
- Setting `[agent] sub_bash_max` (8000): a longer command output of a sub-session is kept in a file, its path given.
- Setting `[agent] replies_wait` (off): an answer whose background still runs, with no question, is read with the next prompt instead of waking its reader.

### Changed

- A sub-session no longer gets `ScheduleWakeup` (`lean_deny`): a `/loop` there needs an interval.

### Fixed

- Closing a session also ends the commands its agent left running (updates, restarts and interrupts leave them).

## v3.24.1 (unofficial) - 2026-12-25

Pictures from the phone, the web page and linked files:
- codex and opencode get the pictures as files (`--image`, `--file`), no longer a path in the text
- a line for the agent alone says where each picture came from, its size and its file (at full size when reduced)
- BMP, TIFF, HEIC and AVIF are converted to JPEG when this computer can read them, else refused with a clear message
- metadata (place, camera) dropped also without magick, and from the copy of a linked picture

### Added
- Agents are told not to wait in a foreground shell (`sleep` over 30 s, `sleep` loops): background command, Monitor or job callback.
- Short lane of the job queue: a command that took seconds before (or `xcluster-run --short`) no longer waits behind a long one.
- Aliases of your shell (Settings > Aliases): each one listed with its value, its category (dangerous, replaces a command, shortcut) and what agents do with it: kept, bypassed (`command <name>`) or refused. Kept in `aliases.json`; `[agent] alias_rights` says whether a session may decide the ones nobody did (`shell_alias` tool).
- What a session reports up to who started it: `session` (default), `all`, `end`, `none`, per session (`session_spawn`, `session_set_mode`, `/report`), with `[agent] report_rule`, `report_max`, `report_everything`.
- A parent may subscribe to the steps, errors or ends of a child, and take the results of its xcluster jobs without waking it (`job_report`; `report` / `on` of a job).
- `session_status` and `session_list` give the last kept text and its time.
- A blocked session (permission, question) is told to who started it; background work that died without waking its session is told once.
- Setting `sessions.sleep_idle_minutes` (0 = off, never under 60): a session left alone that long stops its agent and resumes at its next prompt.

### Changed
- The step of a wait is kept in its session: no longer sent up after 10 minutes. `relay = "all"` of an older config becomes `report_rule = "all"`.
- Much less memory per instance: a bounded tail of each conversation in memory (the rest read from disk when scrolled, searched or exported), few allocator arenas, memory given back after big work.
- A front-end receives only what changed since its last sync, over one kept connection.
- The pictures, sounds and file previews of a display stay in the log of the session: memory holds a reference, they are read back when shown.
- Restored sessions that are not used start their agent at their first prompt.
- The MCP server of each session is a small binary of its own, `xcluster-mcp`, installed beside `xcluster`.

### Fixed
- A permission or a question of a session under a sub-global goes to that sub-global (it answers it with `session_allow`, one request at a
  time), and a session made a sub-global gets the tool at once.
- The speech recognition no longer stays running, microphone open, when xcluster crashes.
- A changed system prompt is no longer announced as taken at the next start: a resumed conversation keeps it until a compaction or /clear.
- Web page: /update session and /update sessions, and the Restart button of Settings > Overview, work; the Aliases page shows its aliases.
- Compaction sizes by model also match the model the agent runs, not only the one chosen for the session.
- Remote Control is refused, with the reason, when the environment claude inherits holds an API key, another endpoint or a cloud.
- The tokens of sub-agents count in the share of a window a session spent.
- Haiku 5.5: a request over 100k input tokens is priced at its own tier in the numbers read from the transcripts.
- Calls that only ask (`ffmpeg -encoders`, `magick -list format`, `ctest -N`, `--version`) are never queued.
- A heavy command still waiting in the queue is no longer lost when the time limit of the shell that called it ends: xcluster runs it at its turn and wakes its session.
- A sub-session of Claude Code queues its own heavy jobs (`heavy_run`, `jobs_add`) as its prompt says: on by default (`[orchestrator] sub_add`), each call asked like a shell command
- Usage: the share of a window follows the rises of the account. Who spends nothing keeps its percentage; after a reset or a change of account every row starts at 0.
- Usage: beside each percentage, tokens and cost of the same window. Closed or archived sessions, Claude Code outside xcluster and spending from elsewhere have their own rows; the rows add up to the total.
- Usage: the account percentage is the account's own number, written one way everywhere. No estimate between two readings; `~` only before a history of readings exists.
- Images: the default models of openai, google and xai are ones their providers still serve (`gpt-image-2.6-flare`, `gemini-3.1-flash-image`, `grok-imagine-image-2.0`).
- Login states of the agents (claude, codex, opencode, ollama, keyring): asked once for all instances and only after a change (login, logout, credential file, settings, a refused turn, the accounts page), at least every 30 min. Before: every ~10 s by each instance, with every front-end reloading after each check.
- A display updated in place is kept updated after a restart.

---

## v3.24.0 (unofficial) - 2026-12-24

### Added
- Prompt: command mode for a `/command` read only at the start (sign, cost label, coloured name, argument hint) in the terminal, window, web page and app.
- `/kill-session [session]`: stop a hung agent by force; the session stays open, queue held.
- `session_interrupt` with `force: true` (global session, on another session).
- *Later* on any question or permission: the chat goes on, pending list, answer any time.
- State line shows what really runs: compaction, API retry, no event for a while.
- Autonomous mode: `[autonome] silent_minutes` (10) stops and resumes a silent agent.
- Autonomous mode: the global session is briefed at start, at each change and at the end.
- Android app: its last crash kept on the phone and offered to the computer (stack, versions, screen).
- `[sessions] stall_minutes` (10): messages waiting behind a turn without a sign of life: why it holds, one recovery.

### Changed
- Terminal and window: typing and display stay fast in long conversations (built lines kept, work moved off the key path, slow when unfocused).
- Packages: DEB built on Debian 13 and Arch on Arch Linux; a format is published once it installs and runs in a clean container.
- The start menu is back exactly as in 3.22.1 (terminal and window), with the instances behind `i`.
- `[ui] start_instance`: `main` (default), `last`; the instance is no longer asked before the menu.
- A queued prompt or a sub-session reply never cuts a compaction.
- An interrupt without effect says so and offers `/kill-session`.
- A question put on *wait* by the autonomous mode goes to the pending list.
- Permission requests go first in the queue of a busy session.
- Autonomous mode: a request left to the global session past the limit goes to the pending list.
- An interrupt asked during a compaction is sent once it is over.
- An update no longer waits for the turns nor cuts the background: each Claude Code agent is handed over to the new version with its turn, background shells, Monitors, sub-agents, pending permissions and questions. Still waited for: jobs, and agents that can not be handed over. The update *to* 3.24.0 is done by the old version: it cuts once more.
- The window draws the markdown tables of the answers.

### Fixed
- DEB without an architecture (ignored by apt); Arch package installed outside `/usr`.
- Sessions stuck on "waiting for the model" after a popup of xcluster answered mid-turn.
- A screen no longer goes blank on data with a missing value; a part that cannot be drawn says so in its place, the rest stays.
- Tables: an empty cell (often the first of the header) no longer shifts the columns; one splitter for every front-end and the translated view (`\|`, code spans, `<br>`, alignment, no outer pipes; too narrow: the columns left out are told).
- An open question of the global session could hold it, and the sessions behind it, for hours.
- An interrupt that met the end of its turn told the agent it had been cut.
- Remote Control no longer offered with another provider than the claude.ai login.
- Android app: crash at start on Android 11.
- Android app: killed when the process of its page ended (crash, little memory).
- Android app: crash when recreated (fold, font size, language) as the watch service started.
- Android app: crash when a late answer opened a popup on a closed screen.
- Android app: the network coming back was never noticed (missing permission).

## v3.23.1 - 2026-12-24

### Fixed
- Debian packages compressed with `xz`: the Asan package of 3.23.0 was over the file size limit of the packages repository, so 3.23.0 was never published.

## v3.23.0 - 2026-12-23

### Changed
- Burn rate and run-out time measured on the account's readings, a range when uncertain, `measuring…` with too little data.
- Weighted tokens: each kind at the API price of its model (estimate).
- Sources and headers sorted in folders by domain, `include/` and `src/` mirrored.
- The largest files split by responsibility (terminal, window, core, sessions, web).
- Tests sorted by domain, shared fakes in `tests/harness/`.
- Code repeated across the terminal popups, times and model answers shared.
- Vision view redesigned: projects grouped by what matters (needs you, working, steps left, idle, done).
- Vision view: one card per project (state, progress, request, steps, summary, sessions by name), counts and overall progress on top.
- **[MAJOR]** Voice goes to the session on screen when sent, not to global.
- Voice: command words also taken when close (French sound, few letters), never a common word (`step`, `envie`, `sens`...).
- `Ctrl+C` / `Esc` drop a waiting voice prompt once; the next press goes on.
- **[MAJOR]** Vision view in the terminal: `Enter` opens the details of a project instead of closing; `Esc` closes, `t` shows the timeline.
- Vision view summaries in one language (`[language]`), without the repeated project name and path.
- Background work of a session (`F7`, `Alt+B`, web panel, window): by kind - agents, shells, monitors and wake-ups, heavy jobs.
- Session counters: agents apart from shells.

### Added
- `[voice] target`: `current` (default) or `global`; settings page.
- The voice bar keeps a warning while the microphone stays muted.
- "Compaction, by type of session": one context size per type of session.
- Overrides per category or tag, project folder, provider or model.
- `/context 200k`, Ctrl+K and MCP `session_set_context` for one session.
- Sizes 120k, 175k, 250k, 400k, 750k and any value from 100k to 1M.
- The size is shown with the rule that gave it.
- A changed size applies to open sessions once idle, same conversation.
- A size typed from the list (`Custom...` in `Ctrl+K`), min and max shown.
- `/autocompact <size>` as `/context <size>` while xcluster sets the size; alone: the list of sizes.
- `/update session` / `sessions`, `Ctrl+K`, MCP `session_update`: settings waiting applied now.
- A change that would cost tokens waits for a free moment; a setting never compacts a session by itself.
- `[sessions] update_ask_tokens` (100000): a bigger cost asked before applying to all.
- Independent instances: a bare start asks which one, the main one preselected.
- `[ui] start_instance`: `ask` (default), `main`, `last`.
- `--instance <name>`: that xcluster, no start menu (headless commands too).
- Palette: switch to another instance of the computer.
- Agent cards: state, model, time, tokens, current action, result or failure; agents nested under their parent.
- Finished background work folded to one line, failed and waiting ones first.
- Window: project and session names of the vision view open on click.
- Action popups name verb and item on both keys; destructive ones coloured.
- Reason field asks `Why ... it?`, says who gets it; hidden otherwise.
- Cancel / delete / kill with no reason: the owner reads `no reason given`.
- `[sessions] queue_protect` (on): only your queued prompts come back to edit.
- A click on any queued line sends that prompt now.
- Glossary of the translated view: terms kept or fixed, every engine, both directions.
- `[language] glossary`: your terms, over the shipped ones, without restart.
- Names of sessions, projects, categories, tags, providers and models kept.
- Autonomous popup: the option of your setting is marked `(default)` and preselected.
- Free text in that popup: read by an agent, applied only once you confirm.
- `[agent] interpret_by` (`session`): who reads it, `session` or `global`.
- Question popup: `Ctrl+C` or `cancel` stops the request under way (`Alt+C`, `Alt+R`, `Ctrl+G`, free answer being read); the text comes back, no turn stopped.

### Fixed
- Window settings: an invalid value was saved, then silently read as `auto`.
- Terminal settings: a refused value stays in its field, to correct.
- Voice: noise with no letter nor digit is never pending, shown or sent.
- Voice: `F5` closing, `Ctrl+C` / `Esc`, a stop or `enabled = false` remove the live line at once (it stayed for ever).
- Voice: push mode releases the microphone 20 s after `F5` closes (every instance recorded for ever).
- `Ctrl+C` with an empty prompt stops the turn when the voice heard noise.
- Voice: a send word missed by one letter was sent as text.
- Voice: `F5` with the microphone muted or at volume 0 shows an error and the command to fix it.
- Narrow session list: a pending badge no longer cuts the names and shares of the other rows.
- Session list: bottom rows were cut without a sign, the session shown among them; its room now counted in real lines, idle rows compacted first, hidden ones announced and clickable.
- Tiny terminal: the first session and the "more" line are no longer pushed off the list by its group heads.
- Terminal simple mode: cards under the fold reached. Window: the list keeps its scroll on refresh. Web and phone: the session shown is scrolled into view.
- `/autonome`: its popup opens at once, no notice box over it.
- Popups of xcluster show only the controls they handle.
- The translated view no longer turns `sub-global` into `sous-mondial`.
- After a reboot the main one no longer starts by itself over your instances.
- Question put on hold by an update, answered later: no more stuck `working`.
- An update no longer waits for a session whose turn is over.
- Interrupt always ends: no end of turn in 5 s, session idle.
- Agent deaf to the interrupt: a second one stops it, next prompt restarts.
- Interrupt key pressed again: one `interrupted` line, not one per press.
- Burn rate no longer taken from the sessions' token shares (up to 4x too high).
- Cache reads weighted at the price of each model, one scale in every place.
- Turns still running counted in the session, run and instance usage.
- Restored sessions no longer keep an inflated cost from a resumed conversation.
- Question popup: the hint line wraps inside its frame at every width.
- Translated view: a question and its options translated together or not at all.
- Translated view: a broken sentence of the engine is kept in its own words.
- Build: a Python older than 3.11 first in the `PATH` no longer breaks the configure step.

## v3.22.1 - 2026-12-23

### Changed
- Account %: estimated since its report from tokens spent, marked `~`.
- Burn rate: computed every 10 s while turns run, with their tokens.
- Token counts carry `~` while a turn is written.
- Panels: `not told yet` when a provider tells usage at the end only.

### Fixed
- Build failure of v3.17.0 to v3.22.0: helper popups, cost of a result.
- Model shown followed only the turn's start, not a live change.
- A change not yet in use reads `opus-5-6 -> sonnet-5-6`.
- Cost of a running turn: each request priced with its own model.
- Model pickers: aliases show the version and use of their model.
- Totals, turns and session cost moved only at the end of a turn.
- Session cost of a model set in the backend did not follow the turn.
- Running cost: requests of sub-agents counted, `~` while the turn runs.
- Window share of a session stepped down when its turn ended.
- A turn cut by the end of its agent left the totals.
- New session form of an attached interface: sub-kinds struck out.
- `::` groups of an attached interface counted no session.
- A greyed kind of the form says why.
- Permission told to the global: the whole command and paths, never cut short.
- A turn ended normally is no error: none redrawn red or offered for retry.
- F4 after a failure sends `[retry]` with the real reason.
- F4 after your interrupt says so; otherwise just `Go on.`
- Retry / Continue shown as one short line, full text in details.
- `/` mid-prompt: start-only commands greyed at the bottom, Enter sends.
- Terminal interface follows settings changed elsewhere, within a second.
- Crash of the terminal and window showing a window share.
- Possible crash describing the global session with MCP servers set.

## v3.22.0 - 2026-12-23
### Added
- `$name` points at a session category: completion, colour, search, palette.
- `$` completes categories, most used first; a broader node includes its subcategories.
- Agents are told `$name` means the sessions of that category.
### Changed
- `#` completes tags only; a typed `#category` is still coloured and found.

## v3.21.5 - 2026-12-23
### Changed
- Task counts marked "✓9/15" in the lists, apart from tokens.
### Fixed
- Session list: name, tasks, tokens and badge no longer touch.
- Too narrow: percent shortened, tasks moved down, then name cut.
- Tokens of every row end in one column; no number cut.

## v3.21.4 - 2026-12-23
### Changed
- "Tokens" everywhere without cache reads; transcript counts named "answers".
- "last 7 days" named apart from the subscription's 7 d window.
- By account: usage held by no account shown as "not attributed".
### Fixed
- Resumed agents no longer count their whole conversation cost again.
- Ledger records counted twice before are read at their tokens' price.
- Cache read priced by model: estimates were about twice too high.
- Copied transcript messages (resume, fork) counted once for 30 days.
- Restored sessions keep their turns; unknown values show "-".
- Leftover account request files holding a token are removed.

## v3.21.3 - 2026-12-23
### Changed
- The % beside tokens: spent inside the current window, not since the session began.
### Fixed
- No live 5 h window: another one stands in, named; past resets never live.
- One value a window (account or turn, newest wins), with its age when old.
- A total restored without its kinds shows no weighted count.
- Code mode "% saved" from 0 to 100 (no more 108720 %).
- Schedules on `if.usage` found no account window; `xcluster list` context without window.
- Codex and API key sessions no longer show the subscription's %.

## v3.21.2 - 2026-12-23
### Changed
- `/clear` in the `Alt+R` line empties the popup's chat only, nothing sent.
### Fixed
- The web page no longer disables that line while the session rewrites.

## v3.21.1 - 2026-12-23
### Fixed
- `Ctrl+V` that did nothing now says why: empty clipboard, type, tool, failed read.
- Files copied in a file manager are attached by `Ctrl+V` (terminal).
- A picture pasted in a question field of the window is sent, by its path.
- The web page attaches pictures pasted in the question fields.
- Pasted in a popup, a picture is stored with the session asking.
- The hint of a popup field is no longer cut by the keys beside it.
- The chat about a question takes text only, and says so.

## v3.21.0 - 2026-12-23

### Added
- Tools page: skills listed twice tagged duplicate, identical or different.
- Choice of the copy to keep, turn off the others, preview first.
- A whole plugin switched off only when nothing of it is lost.

### Fixed
- Plugin skills set off said still listed (Claude Code ignores it).

## v3.20.0 - 2026-12-22

### Added
- Claude models and thinking levels learned from Claude Code at start.
- Codex: context window and ChatGPT 5 h / 7 d limits shown.

### Changed
- Unknown window, cost or limits: "not available", never 0.
- Non-Claude models behind Claude Code offer no thinking level.

### Fixed
- Codex and Qwen Code: cached tokens no longer counted twice.
- Codex and Qwen Code: no more $0.00 cost.
- Stale Claude model list (5.6 and Fable 5.2 missing).

## v3.19.0 - 2026-12-22

### Added
- Improve the prompt: Alt+I, /improve, Ctrl+K, ✨ button; never sent.
- Before / after: use, improve further, again, in English, revert.
- Code, mentions, files, pasted blocks and a leading command kept identical.
- A real doubt asked in a question popup before rewriting.

## v3.18.1 - 2026-12-22

### Fixed
- Cost panel: burn rows split per window, never glued or cut off.
- Times of another day show their day; "holds" when the reset comes first.
- Side panels: a long value goes on its own row.
- Token totals keep their split by kind over a restart (cache reads no longer input).

## v3.18.0 - 2026-12-22

### Added
- Autonomous mode asks its start in a popup: window, permissions, models, questions, retries.
- `/autonome every=23:00-08:00 [nights=5]`: nightly windows by schedule; `schedule_add` action `autonome`.
- While it runs: only its notifications, on the phone alone when the app answers.
- Mixed questions: product or irreversible ones set aside for you, listed in the recap.
- "Global answers" on the global session's own popups.

### Changed
- `heavy_run` / `jobs_add` ask their permission outside the global session (`sub_add`).
- New web certificate authorities last 5 years and sign only this computer's names.

### Fixed
- The global session could not answer the questions of the `ask` tool.
- A runtime folder that is a link is refused.

## v3.17.0 - 2026-12-22
### Added
- Helper chat: a prompt starting with `?` asks it, never the session.
- Panel in terminal, window and web page; `Alt+C`, `Ctrl+K`, `/helper`.
- Read only: sessions, transcripts, search, settings, usage, docs, files.
- One conversation kept until `/clear`; its own `/clear`, `/model`, `/help`.
- `[helper] model` setting; tokens and cost shown under each answer.
- Test `helper`.

## v3.16.1 - 2026-12-17
### Fixed
- Autonomous mode: quitting it crashed the core (a loop over a temporary).
- Form fields of a display: same dangling loop in the terminal.
- Translated reports: a heading and its paragraph were translated as one block.
- `rendering.md` regenerated with the fixed `compress.py` (its final new line kept).
- Tests: autonome, settings_popup_back, session_settings, restore_answer, mcp_budget.

## v3.16.0 - 2026-12-17
### Changed
- Prompts compressed without loss: 18.1k to 16.4k tokens a turn.
- Readable sources in `templates/source/`, generated by ai-utils `compress.py`.

### Added
- Test `compress_sync`: a prompt out of sync with its source fails.

## v3.15.0 - 2026-12-17
### Added
- Translation policy: `fallback` (the model only where the engine failed).
- Model of the view picked in Settings: haiku, sonnet or opus.
- Translated view per interface: terminal, window, web page.
- Reports (.md) shown by a session: a translated copy to open.

## v3.14.0 - 2026-12-17
### Changed
- Docs: translated view in interfaces, troubleshooting and README features.
- Terminal header: a narrow terminal drops whole keys, never cuts one.

### Fixed
- Terminal: the text of *Map this computer?* no longer touches its border.
- Web page: no tab bar under the login screen on a phone.

## v3.13.0 - 2026-12-17
### Added
- [language]: sessions answer in telegraphic English by default.
- Translated view: local engine first, then a small model.
- Answers, titles and popups shown translated, tagged, original on click.
- Translations cached in `<data>/translations.json`, model under a daily cap.
- [language] prompts: your French prompts sent in English (off).
- Settings > Language page.

## v3.12.0 - 2026-12-17
### Changed
- The global's answers fill the popup on its review: you submit.
- The global, Alt+S and Alt+C told to be critical (hidden).
- `session_allow` takes `notes` for the questions given to the global.

### Fixed
- Terminal popup: the field to the session no longer cut its keys.
- A long session name no longer pushes the field past the border.
- Tests: an unvalidated note never sent, the global's fill never sent.

## v3.11.0 - 2026-12-17
### Added
- Labels guessed at the start: category from the prompt, folder as tag.
- `[sessions] auto_label` and `label_hints` (both on).
- The global session's lists and spawns point out unlabelled sessions.
- Tips: an unused `/command` or palette action told once (`[ui] tips`).
- `tests/labels_auto.py`, unit checks of `auto_category`.

## v3.10.0 - 2026-12-17
### Added
- Each turn tagged with the account logged in then (ledger `account`).
- `/usage` and the `usage` tool: usage per account, the active one first.
- Login state: subscription, API key or not logged in.
- A window past its limit: `over by N%` (`overage_percent`).
- `tests/account_ledger.py`.

### Changed
- `used_percent` held to 100; a switch of login is told once.

## v3.9.0 - 2026-12-17
### Added
- **Autonomous mode** for the user away: `/autonome`, Ctrl+K, the global's `autonome` tool.
- On by itself after `[autonome] idle_minutes` (60) without a prompt while work runs.
- Permissions: global judges, deny ("user away"), allow or Claude Code auto mode.
- Questions: recommended option as a hypothesis, or answered by the global session.
- Costly model requests decided; the global's own questions wait or get answered.
- Stopped sessions retried after growing delays (30 s to 30 min), limit optional.
- A window (`for=8h`, `until=07:30`): at its end nothing more is decided.
- Every screen locked under its dashboard: options, counters, sessions, last decisions.
- Quit asked twice, then a recap: decisions, hypotheses, tokens spent.
- Every decision logged with its rule; the state survives a core restart.
- Settings page *Autonomous mode*; `tests/autonome.py`.

## v3.8.0 - 2026-12-17
### Added
- Settings Overview and Code mode open on "at a glance" tiles.
- Overview tiles: settings, changed, behind, waiting, notes.
- Code mode tiles: calls, scripts, tokens and cost saved, failures.

### Changed
- Web Overview and Code mode: one card per theme.
- Web Overview: each session's state as a coloured badge.
- Web Debug page: the showcases as a grid of buttons.
- Window: the summary rows drawn as tiles.

## v3.7.0 - 2026-12-17
### Added
- `[ui] tokens_format`: token counts as `both`, `raw` or `weighted`.
- `[ui] tokens_window`: the % of the 5 h window or of the week.
- Token tooltip: exact numbers, weighted count, share of both windows.
- Tooltip in the window list, web header and stats page.

### Changed
- Token counts are live: the running turn is added while it streams.
- Interfaces read both window scales from the core (`percent_scales`).

## v3.6.0 - 2026-12-17
### Added
- **Vision drawn**: the window and the web page draw the common timeline as SVG.
- Vision cards: thumbnail of the last picture made in the project.
- Vision gist: a small model sums up a changed project, view open only.
- Gists cached, 30 a day at most; "summary coming…" while one is made.
- **Token counts on a subscription**: `144k (52k / 3%)` = raw (weighted / share of a 5 h window).
- Shown in the lists, Cost tables, `/info`, `/stats`, stats page, `session_list` (`tokens_label`).
- Narrow: `144k (3%)`. Weights: cache read 0.1, write 1.25 / 2; the % as limits weigh.
- **Burn rate**: % per hour of the 5 h / 7 d windows, run-out time, reset.
- API key: $ per hour and per day. Shown in the Cost panels, `/usage` and the web header.
- Settings `[ui] burn_rate` (on) and `burn_minutes` (30): the sliding window of the rate.
- **Web page**: the running turn's cost and its parts, live (input, output, cache).
- Tests: relay final / all, compact_wait, the token label, the burn rate, the web cost.

### Changed
- xcluster's own MCP tools always allowed in every session's settings (`permissions.allow`).
- The allow rule rides every live tool push too (it replaced `--allowedTools`).

### Fixed
- compact_wait: xcluster's own `/compact` no longer held by the cost confirmation.
- Tool rotation: a short catalog entry keeps its first day (no tool "new" again).

## v3.5.0 - 2026-12-17
### Added
- **Vision view** (`Alt+V`, Ctrl+K *Vision*, `/vision`): every project at a glance.
- A common timeline (done, running, to come), then a card per project.
- Cards: progress from todo lists and tasks, summary, sessions; built from code, 0 token.
- **Session type badges**: root, global, sub-global, sub-session, annex; icon and colour.
- Shown in the lists and the header of the terminal, window and web page.
- **Run while asleep** (`/awake`, Ctrl+K): no idle sleep, sleep menu, lid while working.
- Off by default; `☾ awake` shown; on battery under 20 %, the computer sleeps as usual.
- Settings > Service: *Keep after logout* (`loginctl enable-linger`).
- **Tool rotation**: a hidden tool returns on trial after 7 days (unused), 14 (rare).
- Judged again on its trial calls only; `[tools] back_unused_days`, `back_rare_days`.
- **Costly `/compact` popup**: *Cancel* or *Compact now*, its tokens and API price told.
- **Cost panel**: the running turn split live into input, output, cache write, cache read.
- **Lost MCP server**: the global session restarts on the same conversation, told to you.
- Tests: restart restore, rotation, awake, compact popup, relay, MCP reconnect, vision.
### Changed
- **Tool texts** of the global session shortened, every fact kept:

| tools/list | tools | JSON chars | ~tokens |
| ---------- | ----- | ---------- | ------- |
| v3.4.0     | 100   | 73951      | 20.5k   |
| v3.5.0     | 100   | 70701      | 19.6k   |

- `templates/config.toml` documents `ui.shell_context`, `web.remote*`, `web.shell`, `plugins.*`.
### Fixed
- **Restart restore**: after an update or a crash, the sessions come back by themselves.
- The start menu or the restore question shows only after a real *Quit*.
- Terminal hover cards and popups clear the text behind them (no stray `%s`).
- `::name (s12)` is one link with its id; `a.cpp(12)` links its line too.

## v3.4.0 - 2026-12-17
### Added
- **Clickable files and folders** in every text: answers, tools, tables, code, questions.
- Absolute, `~/`, relative and `[name](path)` paths; names listed under a folder named above.
- Terminal: OSC 8 hyperlinks, `Alt+L` walks them (`Enter` opens); window, web: a click.
- Links never start a script or a launcher: their folder is shown. Web: copies the path.
- **Session ids written `s4`**: shown `::name (s4)`, clickable, in every front-end.
- A renamed session keeps its old names: an old `::name` shows the current one.
- **Group targets** `::sub-session`, `::sub-global`, `::root`, `::global`, `::here`, `::annex`.
- Relative to the chat; `::-group` the others, `:::group` all of them.
- The agent gets the sessions they mean; completion shows their count.
- **Extern mode** per session (`/mode-extern`, `[agent] extern_mode`, default `auto`).
- Files outside its folder: bypass allows, auto asks the global, manual asks you.
- `/mode-local` = `/mode`; both modes shown by `/info`.
- **`/compact` cost** told each time; above 2x a prompt, a second `/compact` confirms.
### Changed
- **F4 / Continue**: a `continue` prompt in its own colour, worded by why it stopped.
- API error, usage limit, refused permission, crash, interrupt: each its own instruction.
- **Interrupts**: Claude Code's "doesn't want to proceed" shown as *⏹ stopped by the user*.
- The next prompt tells the model: no refusal, go on per the new message.
- **New session form**: a line per kind; sub-kinds greyed without parent; Parent *none*.
- **What the last versions brought** (Services): the last three versions, grouped under their version.
- Rules of the sessions: `command <cmd>` first; `\<cmd>` skips the rtk hook.
### Fixed
- **Permission mode flipping to manual**: a one-turn switch (safety check, classifier) never saved.
- **bypassPermissions** answers what Claude Code still asks (its safety check too), with a line.
- **Permissions to the global session**: each request told once, pending ones in one message.
- **Context fill after `/compact`**: updated at once, not after the next turn.
- **Usage %**: the account % says *account, all apps*; shares use its Claude Code part.
- No Claude Code part told: the shares are marked estimated.
- **By instance**: a row *other* for closed, archived and outside sessions of the window.
- **Switch of Claude account**: windows read again at once; the old account's never shown.
- The account read is named in the usage panel and `xcluster usage`.
- **Text typed next to a paste** no longer glued into it (its colour, marks).

## v3.3.1 - 2026-12-15
### Fixed
- **Agent commands from any prompt**: `/compact`, `/init`... start their message, global session too.
- xcluster's hidden notes wait for the next prompt.
- **Enter while an attachment imports**: the prompt waits, then goes by itself.
- *sending… (waiting for the attachment)* in its place; `Esc` / **Cancel** keeps it.
- **Background commands in the agents panel**: their command line, script and log.
- Script and log open in the editor (terminal `e` / `o`, window buttons).
- **Keep-warm wake-ups**: one dim line *♨ kept warm*, their answer hidden.
- Still in the model's context: its cache untouched.
- Their `ok` never read as the session's answer (`session_wait`, summaries, exports).
- **Keep warm after a cool-down**: on again by itself from the next turn.
- Same after a sleep of the PC or a failed wake-up.
- `keep_warm_hours` counts every real turn, a monitor or task wake-up included.
- Tests: `keep_warm_cooled`, `/compact` in `delegate_reminder`, `subagents` background command.

## v3.3.0 - 2026-12-15
### Added
- **Tool and skill manager** (*Settings > Tools*): MCP tools and skills, their calls and tag.
- States `on` / `off` / `manual` / `auto` (`tools.json`), applied live, no restart.
- `manual`: hidden from the model, given for one turn when the prompt names it.
- `[tools] mode = "auto"`: rarely used tools hidden by themselves past `min_history_days` (thresholds in `[tools]`).
- **Features** in the Stats session (`F10`): each feature used over 7 / 30 days.
- **Bypasses** in the Stats session: polls, heavy commands outside the queue.
- Counters of the palette actions and `/commands` (`stats.jsonl`, control `stats_note`).
- Test `tool_manager`.

## v3.2.0 - 2026-12-15
### Added
- **Heavy commands queued by themselves** (`[orchestrator] heavy_shims`).
- `cmake`, `make`, `ctest`, `cargo`, `docker` and 5 more lead to `xcluster-run`.
- Heavy forms wait in the queue; light forms and nested calls run at once.
- **Run logs**: a failed `xcluster-run` command ends with `[full output: <path>]` (`<data>/run-logs`).
- **Poll hint** (`[agent] poll_hint`): a long `sleep` or wait loop gets one line of advice.
- **rtk hook** (`[agent] rtk_hook`): the commands of a session through `rtk hook claude` when rtk is installed.
- **Lean sub-sessions** (`[agent] lean_profile`, `lean_deny`): fewer tools, other projects' skills by name.
- **Connectors of the sub-sessions** (`[agent] sub_connectors`): none unless given.
- MCP `session_connectors`, `session_spawn connectors`.
- **Nudges** (`[agent] list_reminder`, `code_nudge`): stale task list, xcluster tools one by one.
- **Task list badge** in the session lists (`done/total`, warning colour when stale).
- **Answers relayed** (`[agent] relay`, `relay_batch`): final answers only, batched into one turn.
- **Compact while waiting** (`[agent] compact_wait`, off).
- Tests: `heavy_shims.sh`, `nudges.py`, `session_settings.py`.
### Changed
- MCP tool descriptions start with when to use them.
- Rules of the sessions: heavy commands queued by themselves, which tool when.

## v3.1.2 - 2026-12-15
### Fixed
- **Question popups**: every field is the prompt editor, on all front-ends.
- Fields: **Other**, the notes, **Tell the session**, the chat.
- Their colours like the prompt; `@files`, `/commands`, `::sessions`, `#labels` completed.
- Terminal: `/` in a note or **Tell the session** lists the commands too.
- Window: the completion list goes under a field with no room above.
- **Transcript**: the answers and notes of a popup coloured like a prompt sent.
- **Release pipeline**: the CI chain runs as reusable workflows (no waiting race).
- The `gh-pages` pushes retry; two flaky TUI tests wait on their screen.
- The missing releases v2.20.1 to v3.1.1 published.

### Added
- **Prompt colours**: `#label` (a category or tag of the sessions) and `` `code` `` marked.
- `#` completes the labels of the sessions, the most used first.
- `tests/prompt_marks.cpp`: the marks of the prompt and the answers, the `#` trigger.

## v3.1.1 - 2026-12-08
### Fixed
- **Question popup, terminal**: never wider than the screen, its texts and hints wrapped on its width.
- Every line of a note shown (cut without a mark before).
- The option under the cursor whole, or scrolled in itself (`Ctrl+↑` / `Ctrl+↓`, the wheel) with marks.
- The chat within the room the rest leaves; under 114 columns the preview goes under the options.
- A short screen: its keys on one short line, then the preview under the options left out.
- **Terminal**: `≡` instead of `☰` (2 columns in recent terminals: its row shifted).
- **Window**: wrapped on its width (long words broken), never taller than the screen.
- **Page**: columns never pushed over each other; the preview under the options below 760 px.
- **Page**: a long chat scrolls in its area, its field always in sight.
### Added
- Tests `ask_layout` (the layout computations) and `ask_popup_sizes` (the terminal popup, 80x24 to 220x60).

## v3.1.0 - 2026-12-07
### Changed
- **View preferences shared by kind**: the panels of the side panel (skills, tokens, context, cost, usage, git, diff, tools, files, tasks) and the pinned item folded are a preference of a kind of session (global, sub-global, sub-session, annex), no longer of each session: shown, hidden or folded on one session (the palette, a click), every session of its kind follows, live in the terminal, the window, the web page and the app; a new session, a restored one or one whose kind changed takes the view of its kind. `[ui] panels` sets them for a kind never changed. The work of a session (model, effort, mode, permissions, folder, keep warm, labels, pin) stays its own.
### Added
- `ui_pin_fold` command (the interfaces, the web API); `state.json` `views`: the view of each kind.
### Migration
- A `state.json` without `views`: each kind takes the view of its session used last (its last use, then its last request, then the newest).

## v3.0.0 - 2026-12-07
### Changed
- **Breaking: sessions are restricted by default.** The new `[sessions] session_policy` defaults to `parent-child`: a session acts only on its own children (send, read, spawn, close, model, mode, tasks, pins...), a child writes to its parent, reports and replies always pass. The global session no longer reaches the annexes you create in the interfaces. `cross-tree` gives back what any session reached before 3.0.0. You are never limited.
- **The lists ordered by tree**: each global with its sessions depth first, the annexes at the bottom, the neutral sessions last; a header bar per tree and an *Annexes* bar in the list and the grid of the terminal, the window, the web page and the app (shown once there are two groups).
- **The graph by tree**: one root per global, the annexes in a group of their own (terminal, window, web page).
### Added
- **Session trees**: every session has a kind (global, sub-global, sub-session, annex) and a parent. Several globals may exist; `g` stays the primary one. `session_spawn` and `xcluster spawn` in a session's shell make a child of the caller; a lead is a sub-global of the global that asked.
- **Session policies**: `[sessions] session_policy` (`parent-child-strict`, `parent-child`, `siblings`, `all-levels`, `cross-tree`) checked by one function for the MCP tools and the CLI run in a session's shell, a refusal naming the policy; `[sessions] annex_to_global` (`none`, `globals`, `sub-globals`) for the annexes, greyed with `cross-tree`. From `siblings` on, a sub-session gets `session_list`, `session_status`, `session_read` and `session_send`.
- **Promote, demote, reparent, split**: the MCP tools `session_promote`, `session_demote` (children reattached or closed), `session_reparent`, `session_split` (parts started as children with a written brief) and `session_request_split` (a sub-session asks its parent), and `xcluster tree promote|demote|reparent|split`. Callers: the parent, the global of the tree, you. Applied at the end of the running turn; `ultra` orchestration does it at once, `hybrid` and `compact` ask you first. The sessions concerned get a hidden note with their new place, rights and tools.
- **Split suggestions**: the parent of a sub-session is told (hidden note, once per 6 h) when its context is 70 % full, its turn runs for 45 min or 4 tasks wait for it.
- **New session form** (Ctrl+T, the window, the web page, the app): kind and parent fields; an empty folder makes a **neutral** annex in a scratch folder of its own (`<data dir>/scratch/<id>`, kept when it closes), a global without a folder starts in the home, a sub-session or sub-global in its parent's folder.
- Docs: the *Session trees and policies* page (EN / FR).
### Migration
- `state.json` is placed once when read: the global stays one, a lead becomes a sub-global of `g`, a session spawned by a known session its child, any other one a sub-session of `g`. An older version ignores the new fields (`kind`, `parent`).

## v2.24.0 - 2026-12-07
### Added
- **Markdown in the question popups**: the question, the labels and descriptions of the options, the chat about them and the *Other* answer are drawn as Markdown (bold, italic, inline code, links, `::name` session links, bullets, short tables, fenced code) in the terminal (`mdRows_`), the window (rich text, `md_html`), the web page and the Android app (the renderer of the transcript). A click on a link opens it (a `::name`: that session shown or restored) and never selects nor submits the option of its row; the previews are unchanged. One parser for the terminal and the window: `cluster::md_spans` / `md_blocks` / `md_html` (unit tests in `tests/line_editor.cpp`).

## v2.23.1 - 2026-12-07
### Fixed
- **A change of settings never sends a prompt again**: `/model`, `/effort`, the billing, the models policy, a restart for a setting (work method, orchestration...) or of the global session restarted the agent at once, dropped the running turn and sent its prompt again (`Manager::replace_` gave back `Session::unfinished()`, which held the prompt of the running turn). Now the prompt of a turn is never sent again; the model changes live on an Anthropic provider (control request `set_model`: the same agent, from its next request); the effort, the billing and a model claude refuses live wait for the end of the running turn (the queue held, `Manager::agentChange_` / `deferredTick_`), then a new agent on the same conversation takes the prompts queued meanwhile, once. `tests/no_replay.py` (model, effort, permission mode, settings notes, a restart for a setting, a model refused live, the global session; idle and working). `model_warn`, `model_change`, `relaunch_prompt` follow the live model (no new agent for a model).

## v2.23.0 - 2026-12-07
### Changed
- **Keep warm: the cache life is a choice** (`[sessions] keep_warm_ttl`): `5` (about 14 wake-ups an hour, safe with any cache, the default), `60` (one an hour, needs the 1 h cache; in usage overage the cache falls back to 5 min and the wake-up comes too late), `auto` (the cache each session's turns really write, read from their usage: `ephemeral_5m` / `ephemeral_1h` tokens; 5 until seen). Shown in the settings of every front-end only while keep warm is on; an old number is read as the nearest of 5 / 60. The wake-up timing is computed per session (`cluster::cache_ttl`, `cluster::keep_warm_due`); the tests use `XCLUSTER_KEEP_WARM_SECONDS` for a short cache.

## v2.22.0 - 2026-12-07
### Added
- **`::name` session links in the transcript**: a `::name` or `::id` of a session (open or closed) in a prompt or an answer is a link - underlined in the terminal (mouse on), the window, the web page and the Android app; an unknown name stays text, punctuation after the name is left out, `std::string` and the like are never links. Hover (a long press on touch): a card from what the core holds, no model call - name, id, state, category and tags, summary, last activity, folder, model, turns. Click: the session shown; a closed one restored after a confirmation (terminal: a second click within 5 s, window and web page: a question). One parser / resolver in the core (`cluster::session_refs`, `cluster::session_ref_pick`, `cluster::session_card`), the web page gets the cards with the transcript (`session_refs`); the `::name` mark of the prompt stops before its punctuation the same way. Unit checks and `tests/session_link.py`.

## v2.21.0 - 2026-12-07
### Added
- **A cost badge on each entry of the `/` completion**: `local · 0 tok` (bold green: xcluster alone, no token, the session not woken - `/clear`, `/model`, `/mode`, `/rename`, `/cd`, `/close`, `/cost`, `/context`, `/export`...), `agent · 0 tok` (the agent's CLI answers without its model: its own `/context`, `/cost`, `/status`, `/todos`, `/release-notes`, `/mcp`...), `tokens` (orange: a turn of the model - the skills, the plugins, the agent's `/compact`, `/init`, `/review`, any command not listed, and xcluster's `/continue`, `/retry`, `/now`, `/keepwarm`, `/schedule`, `/describe` that make the session or a small model work). Terminal, window (its legend in the tooltip), web page and Android app (its legend under the list). One table in the core (`cluster::slash_cost`), a new command counted as `tokens` until listed.
- Unit checks of the table (every command of xcluster, the agent's own, a skill of the same name, a command not listed); `tests/slash_cost.py` (the field of each entry, the badges and the legend drawn in a terminal).

## v2.20.2 - 2026-12-07
### Fixed
- **The line of the turn floating in the middle of a short transcript**: the live block of a session (`✻ Running 2 tools… (turn 32s · ↓ 929 tokens · Ctrl+C to interrupt)` with its tools, the live thinking, the `⧗ queued:` / `↳ given:` prompts) was drawn right after the last entry, so a transcript shorter than its view showed it in the middle with an empty space under it. It is now pinned at the bottom of the transcript, just above the prompt, whatever its length; a longer transcript still scrolls above it. Terminal (blank rows above the block), window (a top margin, drawn again when the view is resized) and web page / Android app (`#turnState` pushed to the bottom).
- `tests/live_bottom.py` (a transcript of two lines: the line of the turn and a prompt queued meanwhile just above the prompt, the entries still at the top).

## v2.20.1 - 2026-12-06
### Fixed
- **A transcript shown almost empty (`↑ 43 older entries - scroll up to see them` and two file cards)**: each transcript keeps its newest entries in memory within `memory_mb` (1 MB), and a file card carries the picture of its preview, so two cards of ~600 KB pushed every entry before them out of memory; the session then showed only them until scrolled up. Past its budget a transcript now keeps its last 60 entries while they stay under 8 MB, and a transcript too short to fill its view reads its older entries at once (terminal, window, web page), never waiting for a scroll.
- `tests/older_fill.py` (two heavy cards after 43 answers: all kept; 20 cards of 1.2 MB: a few kept, then the terminal fills its view with the older ones).

## v2.20.0 - 2026-12-06
### Added
- **A folded line of the transcript is clicked like Ctrl+O**: `… +12 lines (Ctrl+O to expand)`, `∴ Thinking (Ctrl+O to expand)`, `… N lines before` of a terminal display and the hint of a `details` are lit under the mouse in the terminal and a click shows every part in full; a click on `∴ Thinking…` shown folds them again. In the window, the same lines are links.
- `tests/fold_click.py` (hover, unfold, fold again), and a fake tool result of 10 lines in `tests/fake_claude.py` (`toolout`).

### Fixed
- **The time of an audio that never moved**: only a WAV had its length, so an MP3, an Ogg or a FLAC showed `?:??` and its cursor stayed at the start. The length is now read from the headers (WAV, MP3 - its Xing / Info / VBRI count, else its frames -, Ogg Vorbis / Opus, FLAC, MP4 / M4A), else from `ffprobe` when installed, once when the display is made (`seconds`); the cursor moves with the time played. A length still unknown: the dot goes back and forth while it plays. The window shows the length next to ▶ play.
- Unit checks of the length of each kind; `tests/display_bounds.py`: an MP3 shows `0:02`, files of every kind cut in their headers stay drawn.

## v2.19.4 - 2026-12-06
### Added
- **`/usage`: a total under the table by instance**, apart under a rule and in bold: the tokens of today, 7 days and lifetime, the cost and the share of each window of every instance. With more instances than the popup holds, only the rows between the header and the total scroll, both always in sight: in the terminal ↑ / ↓, PgUp / PgDn, Home / End and the wheel move them (the popup's own scroll when it is still taller than the screen), the rows out of sight told in the rules (`▲ 5`, `▼ 22`) and the hint (`the rows (1-4 / 26)`); on the web page the body scrolls past 12 rows (its header and total sticky); the window shows the total the same way. Any table of a popup with a rule after its body gets that total row.
- `tests/usage_total.py` (25 instances in a 40-row terminal: the total in sight, the rows scrolled, Home / End).

## v2.19.3 - 2026-12-06
### Fixed
- **`/usage`: the scopes say what they cover, and this instance has its row.** The share of a window of *this session* (~2 %) next to the `●` line of the instance (~7 %) looked wrong; it was the session asking alone, the instance being every session of it and every run. The table now names the session (`this session (name)`), says since when the run counts (`this run of xcluster (since 14:03)`, every session of this instance since its core started), adds `this instance (name)` (every run of it, its `●` line below) between this run and every instance, and its note says the four are inside each other and where the windows, today, 7 days and lifetime are read from. The shares of the four are taken over the same whole, so they never shrink from one to the next. The MCP tool `usage`, the FAQ and the readme say it.
- `tests/usage_scopes.py`: this instance between this run and every instance, the shares growing, the names in `/usage`.

## v2.19.2 - 2026-12-06
### Fixed
- **The history of the prompt keeps each prompt's own images and pastes** (terminal, window): ↑ / ↓ no longer piles up the chips of every prompt browsed (`[Image #1] a.png  [Image #1] b.png  ...` left above the prompt, back on the one being written too); each prompt shows only its own, and the prompt being written comes back with its own. In the window, an `[Image #1]` of the prompt being written could be sent as the picture of a prompt browsed meanwhile: it is its own again. In the terminal a prompt taken back from the queue (↑, Esc) gets only its own chips too.
- A prompt loaded again (stash, history, a queued prompt) with a pasted text kept its marks twice around its block: once now.
- `tests/history_chips.py` (↑ / ↓ over two prompts with a picture each, back to the prompt being written), the unit test of the editor (each prompt loaded with its own blocks, the one written back the same).

## v2.19.1 - 2026-12-05
### Changed
- **Ctrl+C clears the prompt before it stops the turn** (terminal, window): a prompt written (a selection: copied, like before) is cleared and the running turn goes on, told by *prompt cleared (Ctrl+C again: stop the turn)*; on an empty prompt Ctrl+C stops the turn as before, and with nothing running a second one within 2 s quits. A reading of the voice after its turn stops on an empty prompt too. The help of the keys (F1), the keys page, the FAQ, the voice page and `config.toml` say it.
- `tests/interrupt_prompt.py` (the prompt cleared and the turn going on, then stopped, then the quit asked).

## v2.19.0 - 2026-12-05
### Added
- **A prompt sent stays as it was written** in the transcript (terminal, window, web page, the cards of the page): its pictures are `[Image #N]` again (one number a file, in the order of the text), not `[Image: <path>]`, and a paste longer than `[ui] paste_lines` / `paste_chars` is its `[Pasted text #N +L lines]`, not its lines (a shorter one stays inline, a shade apart as before). The mouse on one previews it - the picture (terminal: in a corner of the transcript, window: a tooltip, page: a thumbnail), the first lines of the text - and a click opens it: the picture in `[ui] image_viewer` (else the desktop's program; a new tab on the page), the whole text in a popup (`Copy` in the window and on the page). The entry and what the agent gets are unchanged.
- The web page gets a prompt with its parts (`parts`: the label, its bytes in the text, the picture or what was pasted); `/api/picture` also sends a picture of a prompt of the session (`[Image: <path>]` of its entry), never a hidden file.
- `tests/sent_short.py` (terminal: the labels, the previews, the popup, the viewer), `tests/web_picture.py` (the page), the unit test of `cluster::sent_shown`.

### Fixed
- `tests/settings_popup_back.py` looks for the line of the setting (its dots), not its words: the changes of this version, shown in the settings, held them and the test stopped on that page.

## v2.18.1 - 2026-12-05
### Changed
- The search of the settings (`/` in the page, `setting:` in the palette, `settings_search` of the global session, the window) and the search of the docs leave out the *Overview* and *Debug* pages: their lines are the settings of the other pages again, or no setting (a session, a note, a showcase, a sound).

### Fixed
- Terminal: a popup opened from the settings (*Code mode > Stats · xcluster's code mode*, *Settings > MCP > Code mode: what it learned*, a note or a stats line in full, the key of a provider, its login) is drawn over the settings, and `Esc` goes back to them on the same page and the same line, the changes not saved kept; it went back to the sessions. The answer of an action run from them is told at their bottom.
- `tests/settings_popup_back.py`.

## v2.18.0 - 2026-12-05
### Added
- **Image generation** (`[images]`, *Settings > Images*, protected, off by default): the MCP tool `image_generate` (the global session, a sub-global, the sub-sessions of every agent) makes an image with OpenAI (`gpt-image-1`, any OpenAI-compatible `url`), Google (Imagen, Gemini images), xAI, Stability, Replicate, fal, Black Forest Labs (FLUX), a local ComfyUI (its first checkpoint or a `workflow` of the user) or Ollama; `ask` (default) asks the user each image with its prompt and tells its path back as a `[reply]`, else it is made during the call (`view` shows it to the agent); `max_per_day` (20), `out` in the folder of the session only, every image written down in `images/log.jsonl`.
- The key providers `google`, `xai`, `stability`, `replicate`, `fal`, `bfl` (`xcluster auth login <provider>`), not agent backends; the key goes to the image script in its environment, never on a command line.
- `tests/images.py` (a fake server for the providers); the docs: the page *Image generation*, the security page, the protected settings, the glossary; the system prompts of the sessions, the sub-globals and the global session name the tool.

## v2.17.0 - 2026-12-05
### Added
- **Shared connectors** (`[mcp] shared` = `off` (default) | `custom` | `all`, *Settings > MCP*, protected, confirmed first): the custom MCP servers of `[mcp] servers` - and with `all` xcluster's own server, scoped to the session - given to the sub-sessions of every agent at their next start: Claude Code in its MCP config, codex by `-c mcp_servers.<name>.*` (right after `exec`), opencode by `OPENCODE_CONFIG_CONTENT`, qwen by a system settings file of its own (`QWEN_CODE_SYSTEM_SETTINGS_PATH`, the computer's one kept in it).
- `xcluster mcp-run <name>`: a local server of `[mcp] servers` run in its place; codex gets this line, so the arguments of a server (a key among them) stay off its command line.
- `tests/shared_connectors.py`; the docs: *Shared connectors* in Callbacks and MCP, the security page, the protected settings, the glossary.

### Fixed
- `tests/ask_restart.py` waits longer for the answer of the call asked again (it failed on a loaded machine).

## v2.16.0 - 2026-12-05
### Added
- **A team of providers** (`[policy] team`, off by default): the global session splits a task by role and starts each part with `session_spawn` `role` on the provider of that role (`[policy] roles`: `plan=anthropic/opus`, `code=codex`, `review=anthropic/sonnet`, `cheap=ollama/qwen3`, any role name; a backend given wins). The role shows as a muted badge (`code·codex`) beside the category of the session in the terminal, the window and the web page, kept with the session.
- **The cross review** (`[policy] cross_review` = `off` (default) | `on_demand` | `auto`, `[policy] review_with`): `review_request` has the changes of a session (`git status`, `git diff HEAD`, the last commits) read by an agent of another provider in a one-shot session `review-<name>` that edits nothing; its answer goes to the session reviewed as `[review by <backend> of your changes]`, which checks and fixes. The user and the global session for any session, a sub-global for its category, a sub-session for its own changes. `auto`: a turn that changed the git repository of a session is reviewed by itself (never the global session, a sub-global, a reviewer, nor the turn of the fixes after a review).
- `models_policy` gives `team`, `roles`, `cross_review` and `review_with`; the sub-sessions, the sub-globals and the routing guide of the global session say when to ask a review; a change of these settings is told to the sessions it concerns.
- *Settings > Model policy*: the rows *Team of providers*, *Roles*, *Cross review*, *Reviewer*; `tests/team_review.py`.

### Changed
- `tests/prompt_tools.py`: the values of the choice settings count as known words of the system prompts.

### Fixed
- `tests/sub_global.py` waits for the arguments of the agent of the lead (it failed on a loaded machine).

## v2.15.0 - 2026-12-05
### Added
- **Sub-globals**: `lead_spawn` of the global session starts a lead per category (`lead-<category>`, one per category, `[global] max_leads` at once) that drives the sessions of its category and reports to the global session; `[global] leads`: `ask` (default: a popup with the category, its sessions and the reason), `auto`, `off`, both protected.
- Its rights, checked by the core: `session_list` / `status` / `read` / `send` / `wait` / `interrupt` / `close` / `describe` for the sessions of its category only (their category stays), tasks and schedules for them, the orchestrator when it is on; `git push` taken away from its agent and `lead_push` asked to the user each time with `git status` and the commits going out.
- `templates/lead.md`: the part of the system prompt of a sub-global; the global session's prompt tells when to start one.
- `tests/prompt_tools.py`: every tool, argument and setting the system prompts name exists for the session that reads them (the global session, a sub-session, a sub-global).

## v2.14.0 - 2026-12-05
### Added
- **The skills of the sessions**, MCP tools of xcluster for the global session and the sub-sessions: `skill_list` (xcluster's, the user's, the project's, a plugin source's, the other agents'), `skill_read` (never a file out of the skill), `skill_check` (the Agent Skills format: the `---` block, the name of the folder, the description, the files it names, its scripts), `skill_audit` (each line against rules - a script downloaded and run, a tree of the home removed, root, keys read and sent out, starting itself later, an encoded blob, a `SKILL.md` telling the agent to ignore its instructions or to hide from the user -, its permissions, its integrity against what xcluster wrote: `danger` / `review` / `clean`) and `skill_create` at once; `skill_write`, `skill_install` (a folder, a `.zip`, a repository, checked and audited first) and `skill_remove` (to `<data>/skills-trash`) only after the user's Allow, the diff or the audit beside it, the answer told to the session.
- `[plugins] skills_dir` (empty: `<data>/skills`) and `[plugins] skill_links` (`claude`, `codex` by default; `opencode`, `qwen`, `gemini`, `agents`, a folder): xcluster's skills linked in the skills folder of each agent installed, put back at the start and when these settings change, taken away once the skill, the agent or the folder goes; *Settings > Plugins* shows them with a row per skill (the agents linked, its check, its audit).
- The questions of the core may carry a preview beside an option (the diff of a skill, its audit).

## v2.13.0 - 2026-12-05
### Added
- **Settings > Code mode**, a special page with *Overview* and *Debug*: the stats of xcluster's code mode (its scripts, what they saved, the heavy turns, each tool) and of the code-mode skill (`codemode.py stats --format json`, read in the background every minute, never waited for) for a period - `[mcp] code_stats_period` = `1d` | `7d` (default) | `30d` | `all` - in total, by server and by profile; the skill's settings (priority `tokens` / `cost`, sandbox - protected -, `remind_after`, `compress_over_tokens`) written in its own `config.json`.
- **A route per custom MCP server**: `internal` (xcluster's `execute`), `external` (the code-mode skill drives it: put in its `servers.json` with the origin `xcluster`, taken back once the route changes, and its `codemode` server given to the global session unless Claude Code has it), `direct` or `auto` (the learned behaviour, as before). A profile's `mode:` wins, then `[mcp_sources] <name>`, then `[mcp] code_default`; a change of the routes leaves the global session behind until its next start, like the other settings taken at the start.
- The **profiles** of the code mode (the notes per kind of server of the code-mode skill, with an optional `mode:`) listed, read and written by every session with the MCP tools `code_profile_list`, `code_profile_read` and `code_profile_write` (the header checked); their system prompts say when to write one.

### Fixed
- The MCP config of the global session written at each of its starts, not only the first: a restart for a change of settings (custom servers, code mode) started it with the old servers.
- Loops over the entries of a JSON returned by a call (the custom servers, the screens of the docs) kept it alive instead of reading freed memory.

## v2.12.0 - 2026-12-04
### Added
- The global session reminded to dispatch (`[agent] delegate_reminder` = `both` (default) | `prompt` | `work` | `off`, *Agent > Global session: dispatch reminder*): a hidden `<xcluster-reminder>` with each prompt you send it (never with a callback) - the work of a project goes to the sub-session of that project and it ends its turn while the answer comes back - and, once a turn at its next step, when it does the work itself (an edit out of its folder, a build, a test, five reads or commands): send the rest with what it found. Never in its transcript.
- `xcluster send` and `xcluster spawn` typed by the global session in its own shell work like its tools `session_send` / `session_spawn`: the answer comes back to it as `[reply from ...]` (also the turns its background wakes up), its limits apply, its prompt is marked `[from the global session]`; `--no-reply` when it does not need the answer.

### Changed
- The system prompt of the global session: the work of a project it notices doing itself is handed over with what it found; it never writes a script that watches sessions, uses its MCP tools (loaded with ToolSearch when deferred) rather than the command in its shell. The orchestration modes no longer speak of sub-globals, not there yet: work across several sessions goes in one `session_fanout`.

### Fixed
- The answers of the sub-sessions never came back to a global session that sent its prompts with `xcluster send` in its shell instead of its tool (nothing followed them, their background ends neither): it wrote its own watcher script.

## v2.11.0 - 2026-12-04
### Added
- The sessions told when a setting that drives them changes: the model policy, the orchestration, the work method, the questions, the rights of the sub-sessions, the MCP servers, the system prompts and their files, changed from the settings page, `config.toml` or the global session. Each session it concerns gets a hidden note (`<xcluster-settings-change>`: what changed, before -> after, the regenerated part of its system prompt) with its next prompt or at the next step of a turn running; the global session is never told its own change. `[agent] change_notes` = `hidden` (default) | `line` | `full` says how it shows in their transcript.
- A setting taken at the start of an agent only leaves the session behind: an idle one is started again on it (same conversation) once its prompt cache is cold; *Settings > Overview > Restart the sessions behind* (control `restart_behind`) does it now, the tokens read again told first.
- The **Overview** settings page, apart at the end with *Debug* (their tabs on a line of their own, a group of its own on the web page, marked ◆ in the window): every setting that drives the agents by theme, its value and its default when it differs (✱), opened on its page by Enter / a click; the state of each session (up to date, a note waiting, behind); the last notes given, in full.

### Fixed
- `queue_given = auto`: a long prompt already given and not taken yet counts in the choice, so the next one waits for the next step instead of going with it.

## v2.10.0 - 2026-12-04
### Added
- Two work methods (`[agent] work_method`): `plan-verify` - a plan validated by you first for a large request, every task done or dispatched, then ONE global check of the whole (build, every test, style, audits together, never a check per task), the problems fixed and the whole check run again, in passes until one finds nothing - and `tasks-verify`, the same without the plan.

### Fixed
- The supervisor follows the choice when the list is longer or wider than the screen: in the terminal the list scrolls with the instance chosen (its sessions in details with it, a scroll bar on the side, the title and the keys kept) and its long lines wrap instead of being cut; in the window the list rebuilt every 1.5 s keeps the row chosen and the place scrolled to instead of going back to the top.

## v2.9.0 - 2026-12-04
### Added
- `[sessions] queue_given = one`: the prompts queued while a turn runs given to claude **one a step** - the next one once claude took the previous one - instead of all at once.

### Changed
- `[sessions] queue_given = auto`, the new default: every prompt waiting given at once only when they go together (from the same one, 2000 characters at most, the context of the session under 70 %, no compaction running), else one a step; `step` (all at once, the old default) and `end` stay.

## v2.8.0 - 2026-12-04
### Added
- **The Android app built with the binary**: `cmake --install` (so `setup.sh` too) builds it at the end of the install when the Android SDK and a JDK are there (`-DXCLUSTER_APP=OFF`: not; never as root nor into a `DESTDIR`), and a core of a new version builds it in the background when it starts (`[web] app`, on by default; one build at a time, its log in `<data>/app/build.log`). The web page then serves it at once (`/app.apk`).
- `xcluster app install`: the app put on the phone plugged in by USB (adb found on the PATH or in the SDK; built first when it is older than xcluster; a key that changed: told how to remove the old app). `xcluster app` now tells what the build still needs (the SDK platform, its build tools, a JDK, zip, an image tool) and when the APK is older than xcluster.
- The web page offers the app on every device: *Install the app* in an Android browser, *Download the APK* elsewhere, with its version; not built yet: what it needs.
- The answers of the agents drawn as **markdown** in the web page (headings, lists and numbered lists, quotes, rules, bold, inline code, code blocks with their copy button, tables scrolled sideways), like the terminal and the window; the lines of a card show them without their marks.
- `tests/layout_audit.py`: every screen of the web page (list, chat, every display, grid, graph, hub, tree, settings, alerts, docs, questions, categories, previews, permission, update) driven in Firefox at seven sizes (320x568 to 1920x1080, phones as touch screens), each checked for what overlaps, goes off the screen, spills, is cut, squeezed or too small to touch (`--shots` keeps its screenshots); run by `ctest` at three sizes when Firefox is there (every size: by hand).

### Changed
- **The web page fits every screen**: on a narrow phone its tab bar keeps *Sessions, Chat, Grid, Alerts, Settings* and puts the rest under *⋯ More*; the bar of a session holds its name and one line of details (a tap shows them all); the hint of the prompt and of the settings search shorten with the width; a setting puts its field under its name on a phone upright; the two sides of a comparison one under the other; the description of an option under its name in a question; bigger touch targets in the grid and the hub.
- A popup of questions on a phone: the bar of the session down to its name while it is open, the popup taller, its buttons on two rows; on a phone on its side the top bar and the tabs hidden while it is open; a few lines of the transcript always seen above it.
- The native setup screen of the app (the address of the computer) scrolls (a phone on its side, a big font, many computers found), sized in dp, its buttons spaced, never wider than 560 dp.

### Fixed
- The signing of the app failed with a key made by claude-cluster 1.x (*keystore password was incorrect*): its old password is tried too.
- The menu of the categories of a question popup squeezed down to nothing on a small screen (its list hidden between the title and the buttons).
- The copy button of a code block over its first line; a long line of a comparison, an audio player or a field of the settings wider than their pane (the whole transcript or drawer scrolled sideways).
- A table of an answer cut its long words in letters: they widen their column, the table scrolls sideways.
- The pages embedded in the binary cut in the middle of a UTF-8 character (a compiler warning, *illegal character encoding*): each part now ends with a line.

## v2.7.1 - 2026-12-04
### Fixed
- The line of the turn going on (`✻ Thinking… 4s (turn 12s · ↓ tokens …)`, its tools under it) hidden at the bottom of a transcript that fills the screen as soon as something takes a row under it: the chips of an image or a text pasted in the prompt, a prompt of several lines, the completion, the voice bar, a warning or Remote Control under the header of the session, the reason of a permission - the transcript now gets the rows they really leave
- A session rewriting its questions after *Tell the session* (Alt+R) stayed *waiting* (its question open) while it worked: no line of its turn under its transcript, and its popup stuck on *starting its turn…*. Its call of `ask` returned with the question still open, it is *working* again (its line, its step, time, tokens and tools in the popup and the question bar), *waiting* again once it calls `ask` on them (`update`)

## v2.7.0 - 2026-12-04
### Added
- The question popup shows **what the session at it is doing, live**, like the line of a session: when the global session answers the questions (Ctrl+G, *Global answers*, *la globale*) and when the session asking rewrites them after *Tell* (Alt+R) - who is at it and since when, its step (thinking, writing, running a tool, waiting for the model...), its time, the time and tokens of its turn (thinking included), the tools running with their input and time, or why it waits; *queued* when it ends something else first. In the terminal (under the chat, its spinner going; the popup put aside: in the question bar), the window (under the questions) and the page / the app (at the top of the popup, its times counted every second)

### Changed
- The questions given to the global session keep their popup open instead of closing it with no news: you see its work, you may still answer them yourself, the popup closes once it answered; its turn over without answering them, the popup is back to you with its last words (*answer them here, or give them again*); given twice: refused. The fixed sentence of a rewrite (Alt+R) is replaced by the live turn of the session

## v2.6.0 - 2026-12-04
### Added
- **Questions in categories**: the tool `ask` of the MCP of xcluster takes `categories: [{name, description, questions}]` instead of `questions`, for the big rounds of questions (a `/clarify` of dozens of them): the popup opens on a **menu** of the categories, each marked ✓ answered, ◐ partial (k/K) or ○ empty with its description; the arrows go through the categories, *Next* and *Submit*, Enter (a click, a digit) goes into a category, *Next* into the next one not finished (all answered: *Review all*, every answer by category). A category is answered like the questions were, its last one leading to its review with *Done* (one question: straight back to the menu), Esc or *Menu* back to the menu from anywhere in it
- *Submit* sends every answer at once, after a confirmation that lists the categories left (partial, empty); the agent gets the answers grouped by category, a question left told as `(not answered)` for it to decide or ask again
- Every limit holds per category (`question_count`, `question_options`), and a new setting `[agent] question_categories` (8, 0: no limit, 50 at most) caps the categories of a call; they are told to the agent in the description of the tool and its system prompt, a bigger call refused with the reason
- The three interfaces: the terminal (the menu, the confirmation window, the scoped reviews), the window (a tab per category, ✓ / ◐ / ○ and its count updated as you answer, the review by category with what is left), the page and the app (the menu, the confirmation, the reviews); the control actions `ask category` (`option`, -1: Next), `ask menu` and `ask submit` (`now`); the showcase has *Questions in categories*
- The chat about the questions (Alt+C, Alt+R), the whole session about them (Alt+S) and the global answers (Ctrl+G) see the categories: the questions sorted as the agent gave them, where you are (the menu, a category and its question k/K, a review, the confirmation) and what each category holds; the chat can open the menu (`show: "menu"`) and fill any question by its number across the categories, the global session answers every question of every category with `session_allow`
- A rewrite of the questions by the agent (*Tell*) keeps the categories, the menu and the answers in place; an update or a restart keeps the popup where it was (menu, category, confirmation)

## v2.5.4 - 2026-12-04
### Fixed
- The boxes of the terminal transcript are one colour all around: a code block has its sides the colour of its top (with its language) and bottom (they took the colour of the comments), a table its `│` the colour of its rules (they took the colour of the text, the accent on the header row), its cells keeping theirs

## v2.5.3 - 2026-12-04
### Fixed
- A prompt given to claude while its turn runs (`queue_given = step`) and already taken by it is no longer sent a second time after an update or a quit that stopped that turn: it leaves the queue as soon as claude's transcript says it took it (its id in the command it absorbed at a step, or in its own message), so only the ones it had not taken yet are sent again (a long turn held them as `given` until its end, and the save of the update kept them as never sent)

## v2.5.2 - 2026-12-04
### Fixed
- The parts of the context (the *Context* panel, `/context`) follow it in real time: claude is asked for them while a turn runs too (at a request of the model, every 15 s at most) and after a compaction, not only at the start and at the end of each turn, and what came since they were told is counted in *Messages* (`~`), so the parts always add up to the total (a long turn showed *Messages* 1.3k for a context of 136k)

## v2.5.1 - 2026-12-03
### Fixed
- An update of xcluster no longer cancels the questions waiting for you nor has the agent ask them again: `AskUserQuestion` is answered with a short word (the questions stay open, their answers come as the next message) that stops the turn at once (no refusal of the user, no interrupt of a running tool, no prompt telling it to ask again, the questions never written twice), the tool `ask` of xcluster returns the same to its call; the popup stays open with what you chose, typed and chatted, while the update waits and after it (`asks.json`), and once answered its answers go to the session as a prompt (held during the update, sent after it). A permission of another tool is still asked again by the new version

## v2.5.0 - 2026-12-03
### Added
- The chat about a question (`Alt+C`) has commands of its own, never sent to its model nor to the session: `/clear` empties it (an answer still coming dropped; the questions, the answers and the session untouched), `/model [name]` shows its model or sets it for this chat only (`/model default`: back to `[sessions] chat_model`; kept over a restart), `/help`; another `/command` is told it is none, nothing sent. Their lines (`·`, muted) are never given to its model. In the terminal `/` in the chat completes these only, never the commands of the session (nor in a message to the session, `Alt+R`, or a note)
### Changed
- Each message of the chat about a question tells its model where you are in the popup and what each question holds: answered (and with what, `⚠` carried over a rewrite), on the one shown what is ticked, typed on Other and under the cursor, a text typed on Other not given, the notes on the options, the ones still empty; what you and the session said through `Alt+R` is told as such

## v2.4.1 - 2026-12-03
### Fixed
- `[sessions] chat_model` and `describe_model` take a model alone: `sonnet`, `opus`, `haiku` or `claude-sonnet-5-5` is Anthropic's, another the model of the provider of the session; it was taken for the name of a provider (`no answer: unknown provider 'sonnet'` in the chat about a question). `describe_model = "session"` is the model of the session, like `chat_model`

## v2.4.0 - 2026-12-03
### Added
- `/context` in a popup like `/usage`: a gauge of the context coloured by its level (green, orange past 60%, red past 85%), the auto-compact and the free room, what fills it part by part as Claude Code tells it (a share bar each, the room kept for the auto-compact, the deferred parts apart), its messages by kind, the tokens and cost of the last turn, the running one and since its start; `/context all` (Tab in the terminal, a button in the window and the web page): every session of this instance, the global one first and its sub-sessions, with its state, context gauge, tokens, cost and turns, their sum and the fullest one; `/context <id>`: another session. The gauges of `/usage` take the same colours in every interface
- The review of the answers to a question scrolls when it is taller than 3/5 of the screen (long answers, many questions): *Submit* / *Cancel* always in sight, `↑` / `↓`, `PgUp` / `PgDn`, `Home` / `End` or the wheel over the answers in the terminal with `▲ n line(s) above` / `▼ n more line(s)`, a pane that scrolls in the window and the web page
- `/usage` counts xcluster over every instance of the computer (a row `xcluster, every instance (N)`: the main one and the independent ones, stopped ones too, each from its own ledger) and adds a compact table **by instance** (today, 7 days, lifetime, cost, share of each window, this one marked `●`); the MCP tool `usage` gives it as `scopes.instances`
- The context and the tokens of a session grow in real time while its turn streams: the prompt, the output and the results of the tools guessed at ~4 characters a token (`~` before them in the panels of the terminal and the window, `estimated` in its status), replaced by the real ones as soon as the API tells them (each request read, each answer done); the cost panel shows the turn running guessed from its tokens (`this turn ~$0.04`, added to the session until Claude Code tells its own)
- A preview of an option taller than its pane scrolls in the question popup of the terminal: `Ctrl+↑` / `Ctrl+↓` or the wheel over it, `▲ N line(s) above` and `… N more line(s)` around it, back to its top on another option (the chat about it keeps `PgUp` / `PgDn` and its wheel)
- A note on an option of a question: `n` in the popup of the terminal (a `✎` button in the window and the web page) writes a note on the option under the cursor, shown under it and sent with its answer (`Red (note: ...)`), on a multi choice too; only the options chosen send theirs. Kept over a restart and moved with their option when the session rewrites the questions
- Tell the session about its questions: `Alt+R` in the question popup (a **Tell the session** button and field in the window and the web page) writes to the session asking, in its own conversation (no fork): its call of the tool `ask` returns the message and the popup stays open; the session rewrites, adds or removes questions, options and recommendations in place (`ask` with `update`, per question `was` and `answer`: `keep`, `adapt`, `reset`, and a `reply` shown in the popup). An answer on an unchanged question is kept silently, one on a reworded question kept and marked with a yellow `⚠` until you check it, one on a question of another meaning cleared; answers given while no call waits for them go to the session as a prompt (`[agent] questions = "xcluster"`)
- The questions of the agents survive a restart of xcluster (an update, a crash): kept in `asks.json` with what their popup holds (the answers given, the text typed on Other, the chat), open again once their session runs, as they were; answered, their answers go to the session as a prompt (its call died with the agent) and it goes on, never asked again - an agent that asks the same questions again gets them in that popup. A replaced core no longer continues a turn that was asking: its answers continue it
- The chat about a question fills the answers when you ask it to ("remplis-les", "tick the second one"): it ticks options, writes on Other and opens a question or the review, never sends them; the first time it asks (`⚠ the chat would fill: Q1 Window` - `Alt+Y` allow, remembered for these questions; `Alt+D` ignore, asked again next time), an **Allow** / **Ignore** pair in the window and the web page
- The chat about a question shows its line while the answer comes, like a session: `✻ thinking… 8s · ↓ 120 tokens`, its time and its tokens told as they stream (Claude Code: `stream-json`; the other drivers: its time), in the terminal, the window and the web page
- A whole session about a question: `Alt+S` in the question popup (a **Session** button in the window and the web page) opens a new session with the model of the session asking, its questions, its last messages and the chat about them in its first prompt, told to help you choose and never to answer them itself nor to change files, with the room the chat has not (markdown tables, code, diagrams, pictures, no length); never a fork, the question waits for your answer (its popup back on its session, a chip in the bar)
### Changed
- The screen behind the question popup of the terminal answers the mouse as without the popup: what is under the mouse lit, the wheel scrolls the transcript, the list of sessions, the grid or a pinned item under it (no longer the options of the question), a right click opens its menu; the popup keeps its own keys, wheel and clicks
- The chat about a question (`Alt+C`) answers short (6 lines at most, no table nor code) with a system prompt of its own, and points to `Alt+S` when more room would help
- The one-shot calls of xcluster (the chat about a question, descriptions, summaries) send Claude Code a system prompt of a few lines in place of its own: about 3000 tokens fewer a call (5 times cheaper)

## v2.3.0 - 2026-12-03
### Added
- `[sessions] chat_model`: the model of the chat about a question (Alt+C, *Chat about this*) - empty (the default) a small model (haiku for Anthropic, else the model of the provider of the session), `session` the model of the session, else `<provider>/<model>` (a local one too); its context stays small: the questions, the last 8 messages of the session (900 characters each), the last 12 messages of the chat (the last one whole up to 8000 characters, the ones before cut), never the whole conversation (no fork, no resume)
### Changed
- The answer on **Other** and the chat of a question are the editor of the prompt right in the popup (terminal), no longer moved to the prompt: the completion of `@files`, `/skills` and `::sessions` with its list under the field, the colours, long pastes and pictures of the clipboard (`Ctrl+V`) as blocks, `Alt+Enter` new lines, `Ctrl+E` the field in `$EDITOR`; the prompt typed before waits aside (a line tells it) and comes back once the field is left, a field left keeps its blocks when coming back to it; Enter on Other ticks / unticks it (several choices) or gives the answer, Enter in the chat sends it, ↑↓ past the first / last line go to the options
- The answer on Other keeps a long paste whole (256 KB, was 8000 characters)
- The small models of xcluster (descriptions, summaries, the chat about a question): haiku for Anthropic whatever `describe_model` holds (a summary took the model of the session when it was set)
### Fixed
- Enter on Other of a multiple choice in the terminal: its box drawn as its tick (`[x]` stayed as long as something was typed, so unticking it looked like nothing happened)

## v2.2.0 - 2026-12-03
### Added
- The question popup never locks xcluster: the keys of xcluster pass through it (F9 the settings, Ctrl+T a new session, Ctrl+N / Alt+P / Alt+arrows another session, Alt+G the graph, F2 the layout, Ctrl+K the palette, F10, F7, F1...; in the terminal a click outside it too), the question waiting and its popup back while its session is shown; a question of the global session no longer follows every session shown. **Later** (the new key `question`, Alt+Q, a button in the window and the web page) puts it aside: a chip `? <name> asks` in the bar of the terminal and of the window, Alt+Q or a click brings it back from any session (taken to the session where it is answered), and it comes back by itself once its session is left and shown again. The dialog of the window is no longer modal: the window behind stays usable while it is open (the application quitting leaves the question waiting, never declined).
- The answer on **Other** and the chat of a question edited in the prompt itself (terminal): `Ctrl+E` (the `edit` key) there moves the text to the prompt, a bar `✎` above it - pictures of the clipboard, long texts as blocks, `@files`, `/skills`, `::sessions`, completion and colours like any prompt, `Ctrl+E` again for `$EDITOR`; Enter puts it back (the chat: sent), Esc leaves it as it was, the prompt typed before comes back after (another session shown or the question answered elsewhere: what was typed kept in its field). A paste of a block, several lines on Other or a picture of the clipboard (`Ctrl+V`) go there by themselves; the answer gets the pasted texts whole and the pictures by their path
- The information popups styled (`/info`, `/usage`, `/jobs`, `/shells`, `/tokens`, `/skills`, `/mcp`, the code mode, anything a local command shows in a popup), in the terminal, the window and the web page: a title, tables in a frame with round corners (a header row on its rule, the numbers lined up to the right; `/info` a table of name | value), notes in italics, bullets, keys coloured; `/usage` a gauge for each window of the account. The terminal sizes the popup to its text and scrolls a long one (↑↓, PgUp / PgDn, Home / End, the wheel; its hint tells the rows shown); the window opens it at the size of its text within the screen
### Changed
- Every table drawn the same way: the tables of the transcript (a display or the markdown of an answer) and of the previews of a question get the round corners and the numbers on the right (terminal), a frame in the colour of the borders with the header on the surface (window), a frame with round corners (web page, also the markdown of a display, which had no table)
- "Chat about this" in the terminal moves from Ctrl+T to Alt+C: Ctrl+T is a new session there too, like everywhere.
- Enter on **Other** of a multi choice ticks / unticks it like Enter / Space on any option, and never goes on (terminal; the window: Enter in its field no longer sends the whole set; the web page: Other gets its box, Enter in its field ticks / unticks it); the question goes on with → at the end of its text, Tab, or the Next row
### Fixed
- `/usage` lined up: its header row lost its leading spaces and stood over the wrong columns (the terminal trimmed it)
- The same questions asked twice: a question waited on for more than 30 minutes was dropped by Claude Code (an MCP call silent for 30 min is aborted), its agent asked the same questions again and the answers given in the first popup went to the dead call. The tool `ask` now sends a progress every minute while it waits (when the client gives a progress token), the sessions get `CLAUDE_CODE_MCP_TOOL_IDLE_TIMEOUT` a day (unless set, like `MCP_TOOL_TIMEOUT`), and the same questions asked again by the same session while their popup waits go on in that popup under the new call - what was chosen, typed and chatted kept, the answer given to the live call
- The clicks on Submit / Cancel / back of the review of the questions, on "Chat about this" and on "the global session answers" in the question popup of the terminal (they were never taken).
- "Chat about this" of a question of the tool `ask` (an agent through xcluster's MCP) answered by the model of its session instead of the fixed text of a question of xcluster itself; a question of xcluster itself (a costly model or effort, a change of the work method) has a real chat too, its model told where the question comes from
- The agents no longer try `AskUserQuestion` first (refused: taken away by `[agent] questions = "xcluster"`) before the tool `ask`: every session told by its system prompt which tool asks the user (a section "Questions to the user" built by xcluster from the setting and the sizes, also when a skill, CLAUDE.md or a memory names `AskUserQuestion`); the templates `global.md` / `sessions.md` name the question popup instead

## v2.1.0 - 2026-12-02
### Added
- Code mode for the MCP of the global session (`[mcp] code_mode`: auto by default, on, off; Settings > MCP): the tool `execute` runs one Python script that calls xcluster's tools (`xc`) and the custom servers (`call`, `pmap`, a small MCP client, stdio and HTTP) and only what it prints comes back, with a line telling the calls, what the script read and printed; `search_tools` finds a tool and its arguments; on, only a few tools stay direct (a base, then the ones learned: called alone and small). A profile of its calls (each turn a batch, `<data>/code-mode.json`) drives auto: on when its turns make 3+ calls or get big answers (a quarter to save, 3k tokens at least), off again when its scripts save less than a tenth of what they read or are not used. A switch needs no restart: the client told at once (`notifications/tools/list_changed`), the model by the next answer, a hidden tool still answers, `execute` once off refused with why. Only when the global session runs in `bypassPermissions` (a script runs with the user's rights, like its shell). The custom servers through scripts too (`[mcp] code_external`, their tools out of its list) except the ones of `[mcp] direct_servers` (Blender, Roblox Studio: their tools already run code) and the ones learned (single small calls); Settings > MCP > Code mode: what it learned (the palette `code_mode`, `code_mode_reset`)
- The answers of xcluster's MCP kept small: a budget taken from what is left of the caller's context (a tenth, 1.5k to 8k tokens; `answer_tokens`, `full: true`), past it the biggest lists shortened (the end of a transcript kept) and the longest texts cut, with a second block telling what was cut, what it weighed, the caller's context and how to ask for less; `session_list` in short (`detail: true`); `session_transcript` / `session_messages` narrowed (`query`, `kinds`, `from` / `count`, `max_chars`), `search` (`session`, `limit`, `max_chars`); the MCP tool `summarize` (a small model - haiku for Anthropic - reads a session, a conversation of another agent, a file or a text, the gist comes back; sub-sessions too, files and texts) and `session_context` `summarize: true`; the system prompts tell how to keep the context small
- Token statistics: where the tokens go, today / 7 days / 30 days / lifetime - by kind (input, cache written, cache read, output, thinking), by origin of the turn (prompts, communication between sessions, callbacks of xcluster, keep-warm wake-ups, compactions, turns of the agent itself), by part of the context, by tool (built-in, MCP, xcluster's MCP, skills, agents), by session, model and day, the heaviest turns and the hot spots with what would spend less; each turn of `usage.jsonl` now keeps its origin, its context by part, the tokens of its tool results and its compaction. In the Stats session (`F10`), `/tokens`, the palette, `xcluster tokens`, the control and the MCP tool `token_stats` (compact rtk by default, sections on demand); exported as Markdown, rtk, JSON, HTML or PDF (printed by Qt offscreen, else weasyprint / wkhtmltopdf / Chromium)
- `/usage` by scope: this session, this run of xcluster, each window of the account, today, 7 days, lifetime - the tokens (the cache read included), the ones the limits count (priced as input tokens), the estimated cost and the share of the 5 h / 7 d windows (the counted tokens of the scope among every use of the window on this computer, Claude Code outside xcluster included: the transcripts are now summed by hour too); the same `scopes` in the control and the MCP tool `usage`
- The context panel like `/context` of Claude Code: the real window (its settings, `[sessions] context`) and the auto-compact threshold instead of 200k, a bar coloured by part (system prompt, tools, MCP, memory files, skills, messages), the free room and the room kept for the compaction, each part with its tokens (deferred ones apart) - in the terminal and the window, and in `status` (`context.parts`, `context.auto_compact_at`) for a model; asked after each turn with the control request `get_context_usage`, never a word in the conversation (an older claude: the plain gauge)
- Wipe everything (sensitive) in the palette (control `wipe`, never an agent's): like start over with nothing kept - every session and the trash deleted for good, their logs, attachments, pictures, prompt history, drafts, rewind backups and the conversations Claude Code kept of them (and the memory of the global session) overwritten with zeros then removed, their texts zeroed in the memory of the core and given back to the system
- The tool `ask` of the MCP of xcluster: the questions of the agents without the limit of 4 of `AskUserQuestion` (taken away from the agents of the claude driver), in the same popup of every interface; `[agent] questions` (`xcluster` | `claude`), `question_count` (8) and `question_options` (12) the sizes of the user (0: no limit), told to the agent in the description of the tool, a bigger question refused with its reason; the call waits as long as the user takes (`MCP_TOOL_TIMEOUT` a day unless set), a stopped turn or a closed MCP closes the popup, a decline is told to the agent; the calls of the MCP served in parallel (a question waiting never holds the other tools)
- A prompt sent keeps its special parts a little apart in the transcript (terminal, window, web page): its `/skills` and `/commands`, `@files`, `::sessions`, `[Image ...]` and `[Pasted text ...]` in a shade of its colour and underlined, what was pasted in a shade of its colour (where the pastes are kept with the entry of the transcript)
- Paths that exist in the lines of the tools and their results clickable (terminal, window: a picture in `[ui] image_viewer`, anything else with xdg-open) and pictures previewed on hover; the web page links the pictures a tool named (`/api/picture`: only a path its entry holds, only a picture, never a hidden file)
- `[I` / `[T` typed by hand in the prompt (terminal, window): the pictures (of the prompts sent, the newest of the pictures folder and its screenshots folders) and the texts pasted in the prompts sent proposed, the one chosen put as its `[Image #N]` / `[Pasted text #N]` block; nothing chosen: a plain text
- The popup of a question scrolls its options (`↑ N more options above` / `below`, clickable), `0` picks the tenth; the dialog of the window scrolls its questions
### Changed
- The prompts queued in a Claude Code session taken in the running turn by default, like the queue of Claude Code (`[sessions] queue_given = step`): editable while the agent only writes, given to it as soon as one of its tools runs (a tool starting gives them at once), taken at its next step; `end` keeps the old way
- An option without a preview shows its label and its whole description in the preview pane (terminal, window, web page); the system prompts ask for a preview on every option compared, and for the tool `ask` over `AskUserQuestion`
### Fixed
- The tables of a preview: an empty cell no longer shifts the columns after it (terminal, window), `\|` stays text, the widest column wraps to the width of the pane, the header row and its rule aligned with the cells
- Typing on **Other** (and every one-line field): a margin around the cursor, the letters before and after it stay visible instead of the cursor stuck on the edge

## v2.0.0 - 2026-12-02
### Changed
- **[MAJOR]** Own repository [TsukiNi22/xcluster](https://github.com/TsukiNi22/xcluster), moved out of `tools/claude-cluster` of [ai-utils](https://github.com/TsukiNi22/ai-utils) with its history (no longer built by the `setup.sh` of ai-utils); the versions 1.0.0 to 1.10.1 below were made there, as `claude-cluster` (tags only, no packages)
- **[MAJOR]** Renamed `xcluster`, with no compatibility kept: the binary and its helper `xcluster-run` (was `cluster-run`), the variables `XCLUSTER_*`, the folders `~/.config/xcluster` and `~/.local/share/xcluster`, the Android package `com.xcluster.app` (a new app: the old one is removed by hand), the `xc-` abbreviations (was `cc-`)
- libutils 5.0.0 required (its own major only)
- **[MAJOR]** The documentation is online ([tsukini22.github.io/xcluster/docs](https://tsukini22.github.io/xcluster/docs/), the gh-pages of the repository) instead of embedded in the binary: `/docs` of the web access sends there (its query kept: `embed`, `lang`, `theme`, `q`), the window, the terminal, the app and `xcluster docs open` open it in the browser, `xcluster docs url` gives its address; the frame of the web page allows that site only (CSP `frame-src`)
- The search of the documentation (`xcluster docs search`, the web page, the MCP tool `docs`) reads the index of the site, kept a day in `<data>/docs` (offline: the copy kept, else the address of the search online)
- The map of the contextual help (the `?` of each screen) generated from the `[contexts]` of the docs site at build time, served by the web access as `/docs/docs-map.json`
- The notes of the update popup generated from this CHANGELOG at build time (`cmake/scripts/generate_notes.py`: the entries of the last 40 versions)
- The README in the format of the xsuite, the detail in `readme/*.md` (each part of xcluster, the setup script, the workflows)
### Added
- `xcluster app [build]`: the Android app of the web access, where it is or built on this computer (the Android SDK and a JDK, its own signing key); its sources installed in `<prefix>/share/xcluster/android`, `XCLUSTER_ANDROID_DIR` to use others
- `xcluster name [name|default]` and `[ui] name` (Settings > General): the name of xcluster on this computer, shown by the window, the terminal, the web and terminal pages, the notifications, the desktop entry and the app built next (`xcluster app build`), and a command of its own (`~/.local/bin/<name>` -> xcluster, its bash / zsh / fish completions); a new name removes the command and the completions of the previous one (only what xcluster made), `default` gives the default name again; the core applies a name written in `config.toml`; the identifiers stay `xcluster` (folders, variables, the MCP server, `--version`)
- RPM / DEB / Arch packages, signed, in the package repository of the `gh-pages` branch: `xcluster` (installs `xcluster-op`), `xcluster-op` / `xcluster-db` / `xcluster-as` (one at a time), each with its `-pre` channel, with the completions of bash, zsh and fish; `setup.sh` registers the repository (`--install`, `--pre`, `--no-sudo`), also listed in [my-universe](https://tsukini22.github.io/my-universe/)
- The CI / CD of the xsuite: dispatch, lint (shellcheck, actionlint, xstyle), unit tests (`ctest`: the line editor and 7 isolated checks of the binary), build, packages, the GitHub release from this CHANGELOG, the documentation on gh-pages
### Removed
- **[MAJOR]** `xcluster docs serve` (the documentation alone on a port) and the copy of the site in the binary
- The build of the Android app at install time (`post-install.sh`): `xcluster app build` instead

## v1.10.1 - 2026-11-13
### Changed
- `xstyle`: Move xstyle to its own repository TsukiNi22/xstyle (history kept), installed from its packages (my-universe) instead of the setup.sh
- `repo`: Fewer folders at the root - the 13 categories and the routers under skills/, xcluster under tools/, the reports alone in audit/; README cut from 287 to ~150 lines in the readme-style layout (quick setup, the main commands, an "I want to..." table, routers, categories, tools, context, layout), the details in INSTALL.md (every setup.sh command, selections, tools build, plugin marketplace, claude.ai) and in one README per category (what each skill does, what it installs with it, examples) plus skills/README.md (anatomy of a skill, adding one); every table generated from the skills by scripts/readme.py (a metadata.summary line in each SKILL.md, requires.txt, marketplace.json) and checked by scripts/check.py (frontmatter, summary, requirements, files named, routers, marketplace, README links and tables, setup.sh) in a new CI workflow; setup.sh reads skills/ and tools/, gets doctor [--fix] (links to a moved or removed skill, stale copies, missing requirements) run by update so the old installs repair themselves, tools/ as a category; marketplace, claude.ai build, xcluster CMake / docs site / workflow paths follow (its changelog keeps the history of ai/xcluster), the docs workflow no longer fails on an unset RUNNER variable, .xcluster files ignored
### Fixed
- Sources moved to tools/xcluster (CMake, docs site and its checks find html-style in skills/docs, the changelog reads the history of both folders), docs links to the new folder and to the pages of the ai-utils repository (pages_url was the old skills address)

## v1.10.0 - 2026-11-03
### Added
- Security and bug audit in 7 passes (184 fixes: 6 critical, 37 high, 79 medium, 62 low, each with a regression test; report audit/2026-11-03-security.pdf): a paired device can no longer get a shell with [web] shell = false, JSON nested deep, exceptions out of threads, the use after free at quit, two saves at once on state.json, config readers on stale settings, whole output files of shells read per frame (only their end now); new setting [agent] workflow (the model's own workflows allowed or not), a progress popup while a big image or text is imported, the Other answer of a question kept without Enter, a timer before the reset of the 5h / 7d limits (3d5h, 4h40m, 40m12s), a soundboard in the debug page, agents shown next to the shells (background / foreground, /jobs, /shells, /kill <task id>), callbacks of ended shells and agents reaching the chat (report_status, what a task can use told in the prompts); README, docs (EN / FR); tests

## v1.9.4 - 2026-11-02
### Fixed
- Keep warm no longer fooled by a wake-up that failed: the cache counts from the last request the agent answered (a wake-up sent and never answered used to look like a refresh, so no new try and the cache expired unseen), the wake-up tried again every 10 s until the cache really expires; what stops it is now told in a notice of the session (wake-up refused, cache expired before a wake-up could run, keep_warm_hours reached) and in the debug log (topic keepwarm); README, docs (Settings > Context and keep warm, EN / FR)

## v1.9.3 - 2026-11-01
### Fixed
- Keep warm checked on every case: the sessions marked (/keepwarm) are saved in state.json (the mark was lost at every restart or update: they cooled); the wake-ups no longer held while an update waits for the turns / agents of another session (an hour at most: every session cooled meanwhile), the update waiting for a wake-up turn as for any turn; the check made by time (every 10 s) not by the second of the tick (a slow tick skipped its second and a narrow window with it); README, docs (Settings > Context and keep warm, EN / FR); tests keep_warm_update, keep_warm_restart

## v1.9.2 - 2026-11-01
### Fixed
- Keep warm also while the background of an idle session runs: in the chosen / all modes a session whose shells / agents were still running was skipped (its cache expired with the ♨ shown, a long compilation unloading its context); now woken up like any idle session, the background mode still keeping warm only those; README, docs (Settings > Context and keep warm, EN / FR); test keep_warm_all_background

## v1.9.1 - 2026-10-31
### Fixed
- A keep-warm wake-up is silent: its turn flagged when its prompt is written (warming, a real prompt given during it makes it a real turn), so its sending and its "ok" give no notification (desktop, page, app), sound, face, notice, reply to the global session nor failure popup, and the device of the last real prompt stays the one told of the next turn (a wake-up no longer took its origin); its wake-up never missed: the margin is 16 s at least (checked every 15 s: a shorter window could fall between two checks and the cache was lost); docs: the search of a phone stuck right under the top bar as it is drawn (the embedded copy of the page and the app: at the very top, it floated 56 px down over the text; 48 px sideways); README, docs (Settings > Context and keep warm, EN / FR); tests keep_warm (a wake-up tells nothing), keep_warm_background

## v1.9.0 - 2026-10-29
### Added
- Keep warm never piles up: the previous wake-up, still the last prompt, taken back first (a rewind, no backup kept) and the same prompt sent again on the same cached prefix (one in the conversation at most); its cache counted from the last request of the agent (kept over a take-back: a session taken back by Esc stays warm, a take-back counts as a use for keep_warm_hours); context at most per session ([global] context, [sessions] context: auto or 100k to 1M, CLAUDE_CODE_AUTO_COMPACT_WINDOW given at every start) and session_spawn context (the global session sizes a sub-session to its task, kept with it, out of range refused); a model changed while the context is still loaded (its cache alive, a turn running) asked first in every interface - the tokens it reads again told (this session, or the N sessions of every session), Cancel first / focused, Change anyway, a cache already expired changed at once (palette, /model, the page / app); config.toml template, settings rows, README, docs (Settings > Context and keep warm, Permissions and models > Changing the model of a loaded session, Sub-sessions, EN / FR); tests keep_warm (one wake-up, woken again after a take-back), context_window, model_warn

## v1.8.3 - 2026-10-29
### Fixed
- The terminal fast with big transcripts: a session found without copying every other one (snapshot / resolve), the session list kept while the core's version is the same, the sync of an interface never blocking it (sessions converted before its lock, the unchanged ones moved, not copied), a light list without the entries for the actions and the menus, the markdown of every line without regex (a key: 0.5-1.4 s before, under 30 ms now; a frame 40-70 ms); Ctrl+K: its list kept and refreshed in the background, a long title scrolled with ← / → (… on the cut side, a hint); slow frames / keys in the debug log (topic render)

## v1.8.2 - 2026-10-29
### Fixed
- Ctrl+K: the archived sessions and the conversations of the other agents no longer listed one by one - Archived sessions… (their list, each one restored or deleted for good, the trash emptied) and Import a session from another agent… (the agents with their count, opencode read when opened, then the conversations, imported when picked); the restore shortcut opens that list; tests/palette_handlers.py

## v1.8.1 - 2026-10-29
### Fixed
- Supervisor: update all (U) asks every xcluster at once (the answer of a core read as {data: {done}} instead of a text threw after the first one, so the next ones were never asked), one failing never stops the others

## v1.8.0 - 2026-10-29
### Added
- Schedule a prompt by its steps (the palette's Schedule a prompt…, /schedule; terminal, window, page, app): to whom (the global session by default, this one, another, a new one in a folder), when (once in / at, every N, every day / weekday / week at, a cron), then the prompt, a wrong time refused at its step; the prompt cache of a session counted down (the Cost panel, the session line of the page: left / in use / expired since), keep warm counted from the last turn and asked first when the cache already expired (Cancel the default; anyway: one wake-up at once); an @path with escaped spaces coloured whole; the keys of the question popup wrapped, not cut; supervisor: the window's popup of an outside agent (Cancel the default); one-liners aligned (xstyle CPP-ONELINER-ALIGN); tests/schedule_prompt.py, tests/keep_warm.py
### Fixed
- Its version number (left at 1.7.5 by the release commit)

## v1.7.5 - 2026-10-26
### Fixed
- Supervisor: every popup opens on Cancel (first, focused: a stray Enter does nothing; arrows move, Esc cancels); an agent outside xcluster or a Claude Code job gets real choices (Claude Code's agents view in a new terminal - reply there, a terminal in its folder, copy its folder, open in xcluster when it has a conversation), its question in its popup, a job named by its id (not pid 0); the same in the window (Cancel the default and Esc)

## v1.7.4 - 2026-10-26
### Fixed
- Supervisor: a Claude Code job waiting for you shows what it needs in full (its question, the reply it suggests) on a line under it; the title of an agent cut to the room left (the columns never squeezed)

## v1.7.3 - 2026-10-26
### Fixed
- The settings of the page / app readable on a phone (a rule of the ? button held every help text to 22 px: it ran over the next settings), a row of three (a source, an account) with its note full width; the docs on a phone: one search (under the top bar), not also the big one in the middle (the docs site and better-html-style), the build of the docs depends on html-style's style.css; supervisor: the state of a Claude Code session from its own status file (~/.claude/sessions/<pid>.json) or its transcript (the last entry), its background jobs listed (working / waits for you), the app's Another computer on its page

## v1.7.2 - 2026-10-26
### Fixed
- The Android app updates again: its versionCode major*1000000 + minor*1000 + patch (1.5.0 was below 1.4.123: Android refused it as a downgrade); every core (an independent instance, the web access of the supervisor) serves the app of the main xcluster (/api/version, /app.apk: it said there was none); the page of the supervisor checks for a newer app too

## v1.7.1 - 2026-10-26
### Fixed
- Supervisor: its outside address (tailscale / router) shown in the header and F9, or why it is not reached, with r ask again / T tailscale up / O allow the tailscale certificates; the code copied by a click on it or c (desktop clipboard + OSC 52); D its devices like a session's Web devices (sections, ticks, ping, ages, kick / kick all / ban asked again / unban / untrust, a / t / d a waiting one); a mouse drag selects and copies like in a session; Ctrl+C quits again (its web access closed with it); the window: Copy the code, the outside address and its actions in Web settings

## v1.7.0 - 2026-10-25
### Added
- Supervisor: Enter opens a popup of what to do (open, update, force, stop, start), the risky ones asked again (Yes / No); faces like a session's (>_< working, •_• ! waits for you, -_- idle, z_z stopped) and kinds (◆ main, ◇ independent, ◆ global); the focus a lit bar; F1 the keys, F9 its web access (its settings, its devices: allow / trust / deny, kick, untrust, ban), P the performance of the computer live (CPU model / cores / MHz / °C / use / load, RAM, swap, GPU VRAM / use / °C, disk, pressure, the memory of each core); a device asking to use its web access pops up at once; the other agents of the computer (Claude Code, Codex, OpenCode, Qwen, Gemini, Aider, Ollama in their own terminals) listed live with a coloured state, opened in xcluster as a copy; stopping a xcluster never closes the supervisor (it registers itself), its web access closed when it quits and its core stopped by itself when the supervisor is gone (a crash too); Ctrl+C never quits it; the window in the colours of xcluster with the same (tree, popups, Web settings, Performance); start menu: the descriptions wrapped (its width kept)

## v1.6.0 - 2026-10-25
### Added
- Settings profiles: Settings > Profiles (terminal, window, web page / app) - Save the settings of now as… (any name), and on each profile Apply (asked first; the settings before kept, Undo the last apply), Save the settings of now into it, Rename…, Note…, Archive / Unarchive, Delete (a trash kept 7 days: Restore, Delete for good, then removed with its file); <config>/profiles (index.json, one private .toml each); every xcluster of the computer follows an applied profile at once (they share config.toml and read it again when it changes); service cards: ask:<action>:<question> buttons ask a text first (a field under the card, a dialog, a prompt); control commands profiles / profile; tests profiles (sync between two cores, every action)

## v1.5.0 - 2026-10-25
### Added
- The supervisor (xcluster --supervisor, s in the start menu, the Supervisor button of the window's start dialog): every xcluster of this computer at a glance - the main one and the independent instances, running or stopped with sessions kept - with its version and the one installed, its sessions by state (working, idle, waiting for you, background, queued, errors), its web access and its update; F2 the details (each session: state, queue, agents, keep warm, model); open, smooth update (one / all behind), forced switch (one / all, asked first), stop (asked first) / start, its own web access (w: a core of its own on [web] supervisor_port, the page and the app then show the supervisor and its actions), it runs a newer binary again by itself; control commands supervisor / supervisor_act, hello tells the update offered / running, Control::requestAt; a window version (tree, buttons); keep warm: a background choice ([sessions] keep_warm = background, off by default) - only a session waiting on its background (shells / agents: a long compilation) is woken up before its prompt cache expires, left to cool once it ends; tests supervisor, keep_warm_background

## v1.4.122 - 2026-10-25
### Added
- /update (an ignored version too, /update check: its popup back) and an Update card in Settings > Services (running / installed / offered / ignored; Update now, Offer it again, Check again); a core of another version: a third choice, Force the switch - nothing waited for (its turns and background shells / agents stopped, continued / asked to run again by the new core), the old core asked to update itself (its terminals and windows follow it in place), else stopped by hand after 15 s; keep warm: an idle session woken up a little before its prompt cache expires ([sessions] keep_warm off by default / chosen / all, cache life, margin, for how long), /keepwarm and the palette mark a session, a ♨ on the sessions kept warm (terminal, window, web); tests update_ask, force_switch, keep_warm

## v1.4.121 - 2026-10-25
### Fixed
- A file opened by xcluster (a PDF or picture of a display, a folder, the log) no longer closes by itself after 30 s: the viewer is started really detached (its own session, a child of init, /dev/null for its input and outputs, none of the descriptors of the core) instead of a capture with a timeout that killed its group - terminal, window, core; test detach_open

## v1.4.120 - 2026-10-25
### Added
- The Plugins browser opened from Settings > Plugins goes back to the settings on Esc / close (their page, the changes not saved kept), not to the sessions - terminal, web (the window keeps its settings under it); the failure popup gets a third choice when one fits: the web access not opened on a port in use offers Use port N (the next free one, saved in the settings, the access opened on it) - terminal (u), window, web page / app; tests plugins_settings_back, web_port_other

## v1.4.119 - 2026-10-25
### Added
- Transcripts back to their very start: kept in memory by size ([sessions] memory_mb 1 MB each, memory_total_mb 100 MB all, memory_entries off), their top drawing more then reading the older entries again from the log (older command, a mark with the count) - terminal, window, web; the account usage refreshed past [usage] account_refresh (120 s) and shared by every core of the user (one read, a copy in the cache folder, a lock); Settings > Plugins as one row per source like the Services (counts, last sync, paused / by hand; Enter opens its page in the Plugins browser; + Add a source) - terminal, window, web; the update and the background: every background shell / agent / job labelled safe or dangerous at its start (a tag in the lists), a young safe one stopped and run again after the update, the others and the orchestrator jobs waited for; queues kept over a quit (the sessions stopped after them); tests transcript_memory, account_shared, update_background

## v1.4.118 - 2026-10-25
### Added
- Command triggers for tasks / schedules (on_event command and if.command: stdout exact / contains / regex or exit code, checked every N s or constantly, gives up after N failures or at the first, the owner told); replace of a core of another version without waiting (handoff.json: web access reopened, running turns continued, queued prompts carried over, its watcher stopped too); queues kept over a quit / crash (saved with the state, sent again in order); agent / shell detail whole and wrapped (folded only when very long, f shows all; web title wraps, click for all); terminal graph as a tree, window graph always the tree (hub stays the ring); the window -g start dialog; app disconnect button; desktop notifications fixed (gdbus / notify-send read -1 and a body starting with - as options); https kept with a long host name (a reverse DNS name: the certificate CNs cut at 64, openssl refused them and the web fell back to http); docs home centered on wide screens; better-html-style: the home column centered from 1340px; tests queue_persist, tasks (triggers)

## v1.4.117 - 2026-10-24
### Added
- Callbacks: the ones owed saved with the state (an update or a crash of the core loses none), a task with a session of its own queued by a sub-session calls that sub-session back (its result and its later woken turns), [closed: ...] / [stopped: ...] when a session awaited is closed or its agent stops (its task failed, never left running), a reply whose background still runs says its result follows, system prompts explicit (the final message of each turn is the callback); the unsent prompt kept over a quit / crash (terminal, window: drafts.json; web page / app: their browser) and given back at the next start; the stash tied to its session like the history (its prompts first, taken back first, sessions shown by name); a line kept above / below the cursor in a tall prompt; tests prompt_draft, callbacks (sub-session tasks, close, saved state), line_editor

## v1.4.116 - 2026-10-24
### Added
- Plugins page by source (marketplaces / links first: counts available / installed / enabled, last sync and commit, auto sync every sync_hours, pause; its skills in a checklist: enable / disable / download / remove, update all or some, bulk actions - terminal, window, web); a core crashed is started again from the binary on disk (two updates in a row no longer bring the old version back); callbacks: a sub-session woken by xcluster (task-notification of its command done, a job / tasks result, origin wake, shown woken) calls the global session back with its real result, a one-shot session kept while its background runs; Next / Review / Submit row in the multiple choice questions (terminal); every paste told to the agent between <pasted> and </pasted> (invisible marks, the plain text shown); Ctrl+(Shift+)arrows stop at a line break; tests, README / docs

## v1.4.115 - 2026-10-24
### Changed
- Follow_build - the interface quit from the Reconnecting popup ends whole within 3 s (no thread left behind: it lingered ~20 s once)
### Added
- Simple mode (--simple / --ipad-kid: home of what needs you then a card per session, new task, six settings pages, EN / FR) in the terminal, the window, the page and the app; a session working in its background shown active in every view; settings lists circular; memory guard of the orchestrator (the biggest command / job / agent killed before the system's OOM, the session told why, Processes page: memory per session, the kills) and restart_core setting; heavy jobs opened from the Tasks like an agent (details, output live, actions); a running prompt taken back by Esc Esc only; /close takes the session out of the lists at once and the sync version only grows (a closed session stayed shown); commands / skills of the same name both listed, the one picked kept as a hidden id read by the core; tests memory_guard, slash_ids, close_fast; docs.sh / notify_app.sh / orch_sync / task_states stop their core

## v1.4.114 - 2026-10-24
### Added
- The app finds the computer on the LAN by itself: while the web access is open the core answers its broadcast (UDP 8789, this network only, once per address every 0.5 s) with its name, its port, https and the fingerprint of its authority - never its code; the setup page of the app lists the computers of this network (Search this network, at once when it shows; the one trusted already marked, one tap connects), and when the address it knows no longer answers the app and its notifications find the computer trusted again at its new address before the one from outside; [web] discovery (on by default, protected), README, docs (troubleshooting, security); tests/discovery.py

## v1.4.113 - 2026-10-24
### Added
- Cancelled != finished != stopped: a task whose turn is interrupted is stopped (not done, not failed), the tasks after it never run as if it finished, groups show each end (cancelled ⊘, stopped ⏸) in the terminal, the window and the page, Run again offered for it; session_wait tells how the last turn ended (outcome finished / cancelled / error / closed, finished true only for a real end); smooth update: a session waiting on a question or a permission no longer holds the switch back - its request held (what it asked), its turn stopped, told again by the new version so it asks it again; an interrupted turn drops what it still asked (never Waiting on it); popups: the long help and Reconnecting lines wrapped in their box instead of cut; tests/update_ask.py, tests/task_states.py

## v1.4.112 - 2026-10-24
### Fixed
- A heavy job active (queued, running) no longer breaks the sync of every interface (its count read on a null entry: "cannot use value() with null", Reconnecting right after each start while a job ran); a question past its last one (the review page, a malformed ask) read as an empty one, never a null read; serve runs under a small watcher: a core that crashes (a fault signal, an abort) is started again with its sessions restored - never after a normal end (quit, its last interface gone, a stop), never over another core answering already, at most 5 times in 10 minutes, an update in place still watched; tests/orch_sync.py, tests/core_supervisor.py

## v1.4.111 - 2026-10-24
### Added
- The page and the app take a prompt back like the terminal: ↑ in the empty prompt (or Esc) the prompt queued last out of the queue, else the one sent and not answered yet (Esc: a running turn too; not in the transcript of claude yet: its turn stopped, its text back), unqueue / rewind allowed to the web access; a prompt already given to the agent (sending, its turn running) is taken back with two presses only (↑↑ / Esc Esc within 0.8 s, the first one tells it, never by mistake) - terminal, window, page; a queued one still with one; tests/web_takeback.py, tests/sending_back.py

## v1.4.110 - 2026-10-24
### Added
- A session whose turn is over but whose shells / tasks / agents still run: purple, ~_~ background (terminal, window, page), grey only once they all ended; the agents / shells popup: Alt+B as well as F7, the chosen row a soft full-width bar, a running shell's last lines live in the list, its time going on, its output file found where Claude Code writes it when claude does not tell it, a task matched by its id first (never another agent of the same call); Settings > Services > Processes and version: this interface and the core (version, pid, uptime, build), what the last versions brought, the memory of the core, the interfaces and each session with what runs under it, the tokens of this launch, the shells of a session (or all) stopped; the folder of the session header shortened from its start before anything else is dropped; tests/agents_tty.py, tests/processes_card.py

## v1.4.109 - 2026-10-24
### Fixed
- The core no longer crashes when the voice of the page stops (a wait after kill: always thrown, the web thread ended it - what stopped the core during the last update) nor on a /proc or /sys file gone at its read, a command run in a thread never ends the core (capture); an interface whose core comes back as another build of its own binary runs it (never stuck in Reconnecting), its real error told; the session header fits its width (the (default) marks, a short mode, the folder name dropped in turn, never a field cut, the folder apart); the popups of a choice with ←/→ / Tab and Enter (Reconnecting, map of the computer, a device asking, web confirmations); the code page of the web access and the app in the colours of xcluster (no more orange); builds bounded in memory whatever the -j (cmake/jobs-gate.sh, BUILD_MEMORY_MB / BUILD_JOBS); tests/follow_build.py, tests/header_fit.py

## v1.4.108 - 2026-10-24
### Fixed
- The apk builds again (its Java broken since the attachments: the phones stayed on 1.4.25, without the notification icons nor updates) and its notifications reliable (a loop of a service stopped never stops the one started after it, the network back = the computer asked again at once, a 404 while it restarts not the old mode for good, cookies on disk for a service started again); ↑ on a prompt sent but not answered yet (sending, like Claude Code) takes it back, its turn stopped (terminal, window); tests/android_app.py, tests/sending_back.py

## v1.4.107 - 2026-10-24
### Fixed
- What is on for a run kept across a smooth update: the web access opened (or closed) by hand and a core kept in background are set again by the new version (written just before the switch, read once at its start; Remote Control and the settings were kept already), told in a notice; tests/update_keep.py

## v1.4.106 - 2026-10-24
### Added
- The update tells what it brings: the notes of the versions between (fix / new, embedded in the binary at build time, --notes <version>) and the size of the step (patch / minor / major) in its popup (terminal, window); an update not done yet always visible (top bar of the terminal, the window and its title, the page: waiting for what, installed); a newer version installed while one waits: offered again, Update moves the waiting update to it (one update only, the binary on disk tested again before the switch, a failure sends the held prompts back); each step of a turn summed up in a line from its thinking or its words, like Claude Desktop (terminal, window, page); Remote Control told connected in the conversation once its bridge is up; tests/update_notes.py

## v1.4.105 - 2026-10-23
### Added
- What a session runs itself, seen and managed: its sub-agents (its Agent tool: their type, model, thinking, time, tokens, tools, activity) and its shells in the background (their output), a stop for one alone (stop_task, the session goes on), and the session woken when one ends while it is idle (its task-notification, the callback of Claude Code); terminal (⧉ on the header, F7, /agents, the palette: a list, its activity, small / whole screen), window (a chip, a list with Open / Stop, the window of one small / big), page (⧉ button, a panel, a small window / a big popup); queued prompts kept until the end of the turn by default (editable, cancelled, F8 sends them now; queue_given = step: given to claude at its next step); the Tasks cell of the grid only focused, Enter opens it in the list; the demo with agents; tests/subagents.py

## v1.4.104 - 2026-10-23
### Fixed
- A multiple choice answered by its Other alone: Enter validates it (it no longer unticks it, the answer was lost), its text found again when coming back to it, and Other unticked once its text is emptied (every interface); tests/question_other.py

## v1.4.103 - 2026-10-23
### Fixed
- The smooth update no longer loops until a session stops: once it waits for the turns running, nothing starts a new turn (the queued prompts, the prompts sent meanwhile, the tasks, groups, schedules and wake-ups are held in held.json, in their order), only the running turns are waited for (a permission waiting is named), then the new version sends what was held once its sessions are back; tests/update_hold.py

## v1.4.102 - 2026-10-23
### Fixed
- What a sub-session in auto or dontAsk still asks (a command the classifier cannot check, the safety check of Claude Code) is decided by the global session like in bypassPermissions (it asks the user when it may destroy data); ↑ in the prompt takes the last queued prompt back (out of the queue, the text being written stashed first, never lost); tests/queue_back.py

## v1.4.101 - 2026-10-23
### Fixed
- A sleep / lock of the computer no longer stops the core: its interfaces are timed on the awake clock (a suspend made them look gone for minutes, the core of the interfaces stopped with its sessions, a new one asked the previous run again), a core started again by an interface that lost its own resumes the sessions without asking; the question of an agent never pops up over the Tasks session (terminal, window)

## v1.4.100 - 2026-10-23
### Fixed
- A restored conversation is drawn at once, never typed again word by word (terminal, window): the typewriter only types an answer that arrives live, an answer older than 30 s (a restored transcript, a global session restored after its placeholder, a sync catching up) is shown whole; tests/reveal_restore.py

## v1.4.99 - 2026-10-23
### Fixed
- A global session no longer loads forever at the start of a core opened by its interface (an independent instance...): the control socket of the core opens once the restore question is set (an interface attached before saw no question while the core waited for its answer), and the terminal asks it as soon as the core tells it is waiting

## v1.4.98 - 2026-10-23
### Added
- `skills`: Legal-check and legal-setup (GDPR / RGPD, cookies, mentions legales, terms, consumer law, RGAA / EAA, language, licenses and credits, mandatory mentions, DSA, AI Act, CRA, NIS2, Data Act; global and web scopes, primary sources dated, document templates) and ux skills i18n, i18n-web, theming, theming-web; legal / audit / dev routers, legal-skills and ux-skills plugins, README
### Fixed
- A paste into an answer (question popup) no longer freezes or crashes: Ctrl+V in a text field asks the clipboard for text only (an image there pasted its megabytes of binary), a terminal paste outside the prompt given at once (one request, not one per byte) in valid UTF-8 without C0 / C1 controls, 2000 bytes at most; the core cleans and caps the typed answer of any interface; an action failing in the terminal (Esc while the global session loads...) is told instead of aborting; reading /proc of a process that just ended no longer kills the core; tests/paste_question.py

## v1.4.97 - 2026-10-23
### Added
- Settings: a key given to two actions of the same view marked ! in the warning colour (its line, its keys, the Keys tab; the actions named under it) in the terminal, the window and the page / app; the settings reopened on the page they were left on (terminal, window; the page already did); window screenshot hook waits for a dialog being shot; tests/settings_keys.py

## v1.4.96 - 2026-10-23
### Changed
- Site content - user guide, advanced concepts, reference, FAQ and glossary, EN + FR
- Security overview, security audit report (md + PDF, 13 findings) and its page, contextual help map check
- Docs tool actions
- Docs generator - single empty lines
- System prompts page (EN + FR) with the full texts generated from templates/, and global.md / sessions.md / rendering.md as downloads
### Added
- Documentation site generator - Markdown sources (EN + FR) to self-contained html-style pages, search index, link / style checker, home + install + sub-sessions pages
- Docs reference generators - MCP tools (parsed from the tool schemas), settings page keys, config.toml, key bindings; search entries for tools / settings / keys
- Docs search - word based ranking, typo tolerance, tests (node)
- Docs - gh-pages publication script and workflow (xcluster/ folder only, not enabled until pushed), embedded build (split assets, C++ source), docs tool in the reference
- Documentation embedded in the binary - /docs served by the core (search with c2dmp-hsm, ETag, copy on disk for a browser), docs command and MCP tool, palette entries, ? buttons and docs panel in the web page, apk Open docs, Qt and terminal help, CMake step (python3, optional), tests/docs.sh
- The documentation site integrated (embedded in the binary, /docs of the web access, Ctrl+K and ? in every interface, the apk), xcluster docs serve [port] [lan]: the documentation alone, read only (GET of /docs only, no core, port 8790, this computer unless lan); docs pages updated (five views, docs serve), the site checker reads site.css; start menu: the name of a new instance checked again at every key (a deleted character too), the refused characters named
### Fixed
- Docs search - typo tolerant fallback, deferred index, ?q= prefill, wider results

## v1.4.95 - 2026-10-23
### Fixed
- Window: popups centred, list rows fitted to its width (names and summaries elided, chips wrapped), the grid scrolls instead of enlarging the window, grid cells chosen with a click, the arrows (empty prompt), Alt+arrows, Shift+Enter / Alt+O open the cell, the graph / hub keys of the terminal (zqsd, e / a, Tab a node, Enter, F, Esc) no longer eaten by window shortcuts, the tree opens with Enter

## v1.4.93 - 2026-10-23
### Added
- Window: the Tasks session a cell of the grid, like in the terminal

## v1.4.92 - 2026-10-23
### Fixed
- Window: the Tasks panel outlined like a session card (1.5 px, rounded, antialiased, the accent), visible on its four sides

## v1.4.91 - 2026-10-23
### Fixed
- Window: rounded pills for the chips (the state, the model, the face, the categories and tags, the title: drawn as pictures, rich text has no rounded corners), the title drawn at once after a change of view (no blink), the Tasks session kept and framed when the view changes

## v1.4.90 - 2026-10-23
### Fixed
- Window: the title kept when the view changes, the graph fitted once drawn and without empty categories, the grid from one session, the Tasks panel framed like a session, the tree and the view buttons rounded like the page, the settings no longer report changes never made (compared with what the page showed); window and page start on the list at each start

## v1.4.89 - 2026-10-23
### Fixed
- The terminal page (and the window in terminal mode) underlined and bolded the whole screen: the key mode sequence CSI > 4 ; 1 m was read as a style - the private markers and intermediate bytes are now ignored by both VT parsers

## v1.4.88 - 2026-10-23
### Added
- The five views everywhere (list, grid, graph, hub, tree; F2 / the layout key through them): the graph with the global session in the middle, its categories / sub-globals then their sessions and tags (radial on the page, the taxonomy in the terminal and the window), the hub around it, the tree by folder; the page Grid is the old Board; the phone: a tab per view, themed scroll bars, the prompt buttons aligned

## v1.4.87 - 2026-10-23
### Added
- Demo: one folder per launch (never shared, removed when it stops), quitting stops the core and its agents (no keep in background), the settings read only; the quit key works under a failure popup; chips of the web cards spaced and never clipped

## v1.4.86 - 2026-10-23
### Fixed
- The demo never reaches a real model: every agent but its fake one is a command that fails at once, no account read, no API key read, no local model server asked; the test checks with decoy agents first in the PATH

## v1.4.85 - 2026-10-23
### Added
- The demo loads behind one progress popup (every session, the labels, the agents started together, the tasks and schedules); a restore shows its popup from one session with its count

## v1.4.84 - 2026-10-22
### Added
- Start menu: the independent instances in a list of their own (valid ones only, scrolling, the time since their last use), named when created, deleted with d after a confirmation; the last use of the global session next to Restore

## v1.4.82 - 2026-10-22
### Added
- The start menu, always shown at the start of a terminal: open the running xcluster, an independent instance of its own (sessions, global session, socket; no web access), restore the previous run, start new, quit; [ui] start_menu; README, test

## v1.4.81 - 2026-10-22
### Added
- Demo mode (xcluster --demo [--web]): an instance of its own with fictional projects, sessions, categories, tags, tasks, schedules, usage and a fake agent that thinks and works without end; its web access read only; README, test

## v1.4.80 - 2026-10-22
### Added
- Debug page: the update popup (a pretend version, nothing installed or stopped) and questions whose options carry previews (markdown, diff, table, chart, mock-up, picture)

## v1.4.79 - 2026-10-22
### Added
- [service] keep_awake (no idle suspend while a session works, systemd-inhibit renewed), the update popup choices with the arrows / Tab / Enter and a filled focus

## v1.4.77 - 2026-10-22
### Added
- The Tasks cell of the grid opens in the list layout like the sessions (Shift+Enter / Alt+O, and o)

## v1.4.76 - 2026-10-22
### Added
- F2 leaves the graph (list -> grid -> graph -> list), the top bar kept in the graph, the arrows leave the Tasks cell in the grid, every terminal start on the list layout

## v1.4.74 - 2026-10-22
### Fixed
- The interface froze (no key answered): the default model was resolved at every frame by scanning the whole usage ledger - read at most once a minute now, thread safe

## v1.4.73 - 2026-10-22
### Added
- Code blocks - selection limited to the code text (no box, padding, header; wrapped long lines joined), clearer copy button (plate, hover, pressed, copied for 1.5 s) in the terminal and the web page
- The global session always listed (a placeholder says loading / not running, started again / waiting for r-n-q, never an empty interface); Keys page - invalid alternatives in red, key suggestions; model and thinking shown with (default) in the header, Ctrl+K and the web; API providers in the provider suggestions; /clear starts the tokens and cost again (they were reset after the new session read them); Ctrl+K filters a cached list (no more lag at each letter); the palette Update runs the update with its progress popup; edit field fits its text; prettier copy button; previous-run question (r / n / q) asked at every start again
- Previews in the question popups - an option may carry a preview shown beside the options (terminal of 120+ columns, window, web page / app), following the option chosen or pointed at: markdown with aligned tables and code, a coloured diff, a picture (path or `![](path)`, read by the core for the page: ask_preview), a table / chart display block, a fixed-width mock-up; the system prompts and the README tell the agents to use it
- The default model and thinking level shown before any message (claude/claude-sonnet-5-5 (default), think medium (default), read from the Claude Code settings); the grid layout works with a single session and shows the Tasks as a cell like the others instead of taking the whole screen; the global session loading / restarting / waiting for r-n-q in a popup in the middle of its view; the web header and the session JSON carry the labels
- The grid cells all the same size (Tasks included, reachable with the arrows; Enter on an empty prompt opens the focused session in the list), F2 cycles list / grid / graph, the global loading popup centred in its transcript, the upgrade failure popup shows the running and installed versions
### Fixed
- Terminal mouse selection - the right click pin menu no longer takes every left press, code blocks test (code_select_tty.py)
- The core no longer dies on an invalid UTF-8 string - every JSON dump replaces bad bytes, cuts at 6000 / 4000 bytes keep whole characters (head_utf8), the global session is started again every 15 s until it runs
- The global session always exists and a failing update changes nothing - a core of the interfaces restoring the previous run never started the global session (its start waited for a question nobody asked): started now, and by the tick whenever it is missing; the live update first runs the new binary in isolation and is cancelled (nothing stopped, version kept) when it does not start; the Android manifest provider put back under application (the install post-install failed), the Android app step never fails the install; setup remove deletes a tool binary only, --purge also the build trees; previous sessions restored without asking by default; token economy rules and the orchestration mode (compact / hybrid / ultra) in the prompts; /jobs and /kill <id> for every background job
- Xcluster-run told nothing when the core stopped the command itself - the command ended on the SIGTERM of the core before the wrapper read the event telling who killed it; the event is now waited for a moment (tests/orchestrator.sh passes)
- Enter inserted a new line instead of sending the prompt - the Ctrl+J line feed added with Shift+Enter is what the terminal library delivers for Enter itself; only Shift+Enter (modifyOtherKeys) and Alt+Enter make a new line
- Settings search finds a setting by its key written with spaces (shell context -> shell_context) before descriptions; palette and settings values suggested in the window (completer) and the web page (settings_suggest, names only, never the files of the computer); the graph legend shortened instead of squeezed; every value with a bracket kept for actions; graph_tty test updated (first-start question, root node name); style of the new code
- The Keys page flagged the plus key as invalid (E|+|= drew its + in red, splitting the value in boxes) - the plus itself ("+", "Ctrl++") is a key

## v1.4.72 - 2026-10-21
### Fixed
- Integration of the merged features - garbled hunks put back in place (Tty, Gui, Web, Mcp, Control, Actions, Settings, Manager, web page), job origin of the orchestrator no longer the caller's, prompt origin of a typed prompt, archived sessions in the list, exit of the core with the notification monitor, prompts of the config dir never built from HOME, sub_add off by default (F1: no permission asked on the MCP path), tests isolated (isolate.sh) and updated

## v1.4.71 - 2026-10-21
### Added
- Esc takes the prompt back or rewinds - a running / queued prompt returns to the editor, an empty prompt opens the chooser of the point of the conversation to go back to (backup in rewind/, optional stash), Esc Esc clears a written prompt, [keys] take_back

## v1.4.70 - 2026-10-21
### Added
- Prompt stash list - Ctrl+L lists the stashed prompts (load removes it from the stash, replace / append / cancel over a prompt, remove with undo, clear all in two steps), global stash.json with time and session, [ui] stash_max / stash_full

## v1.4.69 - 2026-10-21
### Added
- Prompt ↑ / ↓ by visual row - a wrapped prompt moves by screen row with a remembered target column (wide characters, chips, grid / list width), the history only on the first / last row

## v1.4.68 - 2026-10-21
### Added
- Graph view labels - no label drawn over another node (placed around its node, status dropped first, then the title shortened, then a dot), the selected node whole on top

## v1.4.67 - 2026-10-21
### Added
- Graph view in the terminal - Alt+G / palette, global and its sessions as boxes and braille links, pan / zoom (mouse, Z Q S D, A E), select, open, legend, minimap, keys graph_* in [keys]

## v1.4.66 - 2026-10-21
### Fixed
- Orchestrator in the schedules and the sub-sessions - the sources of the merged features in CMake, the orchestrator tools of a sub-session, heavy commands of the schedules through the queue, prompt origin of a schedule

## v1.4.65 - 2026-10-21
### Added
- Hub as a tree of the taxonomy, window and web page (and the app) - folds, focus, node filter of the list, archived greyed, set parent / rename / merge / delete, nested list heads, labels placed without collision (grid, plates, level of detail)

## v1.4.64 - 2026-10-21
### Added
- Terminal list - the groups nested by the taxonomy of the categories and tags (one head per level of the path)

## v1.4.63 - 2026-10-21
### Changed
- Editing keys of the text fields - table in the help (F1) and in the README keys section
### Added
- Taxonomy of the categories and tags - a parent per node under global (taxonomy.json, replicated), MCP tool taxonomy, CLI, palette, setting taxonomy_edit, descendants in the session_list filters, nested order of the grouped list

## v1.4.62 - 2026-10-21
### Added
- Text fields as line editors - the Other answer and the chat of a question (several lines), forms (text / number / date), settings values and search, palette / history / transcript filters, rename / describe / cd / vocabulary and the plugin source take the cursor, selection, words, kill ring, undo, clipboard and mouse of the prompt; cursor drawn in the frame; a value stays in its field (a password stays blind)

## v1.4.61 - 2026-10-21
### Added
- Line editor - the prompt editor's cursor, words, selection and undo as one shared class (LineEditor on cluster::Editor): cells (emoji, accents), kill ring (Ctrl+W / Ctrl+U / Ctrl+K / Ctrl+Y, Alt+d), Ctrl+Backspace / Ctrl+Delete, select word, visual-line Up / Down, mouse click / drag / double click, cursor and selection drawn in the frame, long line scrolled with … marks; the prompt gets the keys it did not have, unit test line_editor_test

## v1.4.60 - 2026-10-21
### Fixed
- Scroll anchoring, web page and apk - the transcript keeps its first message shown when it is drawn again (it jumped to the top), per-session place, ↓ new output button, a prompt sent follows the end, lists and pin keep their scroll

## v1.4.59 - 2026-10-21
### Fixed
- Scroll anchoring, window - the transcript keeps its first line shown (entry anchor + pixels) when text is added or resized above, a ↓ new output button when scrolled up

## v1.4.58 - 2026-10-21
### Fixed
- Scroll anchoring, terminal - scrolled up, the first line shown stays on its entry when text is added, grown or folded (new output cue ↓ n new line(s), click / Shift+PageDown: the end)

## v1.4.57 - 2026-10-21
### Added
- Pin for the sub-sessions - session_pin / session_unpin / session_pin_get in the tools of a sub-session (its own view only, setting sub_pin)

## v1.4.56 - 2026-10-21
### Added
- Pin, window and web page - the pinned item above the prompt (live, folds by its title, Unpin, scrolls inside), right click on a message or a block: Pin / Unpin, Alt+P in the web page

## v1.4.55 - 2026-10-21
### Added
- Tasks and schedules for the sub-sessions - their own scoped MCP (task_add, task_list, task_act, schedule_*), settings sub_read / sub_tasks / sub_schedules / sub_spawn / sub_spawn_cap

## v1.4.54 - 2026-10-21
### Added
- Task queue and schedules - triggers (sessions idle, events), own session, priority / timeout / retry / budget, chained results {{tN.result}}; cron, windows, timezone, conditions, spawn / task / command (no model) actions, pause / snooze / ack / dry run

## v1.4.53 - 2026-10-21
### Changed
- Orchestrator in the prompts of the global session and of the sub-sessions (xcluster-run / heavy_run, low profile, job_status instead of polling) and in the README
### Added
- Pin, terminal - the pinned item above the prompt (compact bordered area, folds by its title, Unpin, scrolls inside, live), right click on a message or a block: Pin / Unpin

## v1.4.52 - 2026-10-21
### Added
- Pin, core and MCP - a message or a display block pinned at the bottom of a session's view (session_pin / session_unpin / session_pin_get, settings global_pin and sub_pin, kept with the session, palette Pin / Unpin)

## v1.4.51 - 2026-10-21
### Added
- Heavy jobs in the Tasks session - gauges, queue and kill / stop / resume / priority actions (terminal, window, web page), job menu in the palette

## v1.4.50 - 2026-10-21
### Added
- Work method - presets (task list then review until good, one task at a time, plan first, free) + free text injected in the prompts of the sub-sessions and of the global session; detection proposed by the global session, answered Allow / Deny by the user

## v1.4.49 - 2026-10-21
### Added
- Resource orchestrator - heavy jobs queued and limited (hardware scan, live load / memory / pressure, priorities, kill / stop / resume), xcluster-run wrapper, heavy_run / jobs_* MCP tools, [orchestrator] settings, design note

## v1.4.48 - 2026-10-21
### Added
- Categories and tags of sessions - set by the global session (session_describe) or the user, kept by archive / restore / clear, chips in the lists, session_list filters (category, tag, state), search #tag, list grouped by category

## v1.4.47 - 2026-10-21
### Added
- Prompts coloured by origin - user / mcp / task + scheduled with a header label (terminal, window, web page), origin stored in the transcript, [ui] prompt_origin and prompt_color_*

## v1.4.46 - 2026-10-21
### Added
- Attachments in the apk - the WebView file chooser (Android picker for files and photos, camera photo / video through a small content provider, CAMERA asked once with its reason), content:// URIs uploaded by the page

## v1.4.45 - 2026-10-21
### Added
- Attachments in the window and the terminal - paperclip with Files / Images / Link files (QFileDialog, several files), drop and paste of files and pictures with the link / copy choice, [Image #N] and @path chips, the clipboard image of the terminal stored with the attachments of the session

## v1.4.44 - 2026-10-21
### Added
- Attachments in the web page - paperclip menu (Files, Photo library, Take a photo / video on a phone, Link a file on this computer), drop and paste, chips with thumbnails and a remove, prompts sent with [Image #N] / @path, thumbnails and downloads in the transcript

## v1.4.43 - 2026-10-21
### Added
- The /commands and skills typed in the prompt are coloured like the @files and :: sessions (terminal, window, web page), a first /word that does not exist in red

## v1.4.42 - 2026-10-21
### Added
- Skills and commands told apart by source - /<plugin>:<skill>, /<link>:<skill> for an imported link (the plain /<skill> still works), a coloured source badge in the / completion (terminal, window, web page), the source in the plugin browser and the settings list

## v1.4.41 - 2026-10-21
### Added
- Attachments in the core - per-session storage (size / count caps, MIME sniffing, safe names, images downscaled and stripped of EXIF), link by symlink, /api/attach upload / list / remove / file, session_send attachments for the global session, session_messages shows them, settings page

## v1.4.40 - 2026-10-21
### Added
- Grid navigation and open - arrows move between the cells on an empty prompt, Shift+Enter (grid_open, Alt+O) opens the focused session in the list

## v1.4.39 - 2026-10-21
### Added
- Scrollable session list and grid - wheel over the list, minimum grid cell 38x8 with scrolling rows (rows 1-3 of 5), Alt+arrows / Alt+PageUp / PageDown / Home / End, Ctrl+B then PageUp / PageDown / Home / End

## v1.4.38 - 2026-10-21
### Added
- Terminal without the tabs layout - list and grid only, a stored tabs value shows the list (tabs stays for the window and the web page)

## v1.4.37 - 2026-10-21
### Fixed
- Build - the transcript start / end keys were applied in the wrong functions (palette list, help list, key names, shortcut_, config [keys]), put back in place

## v1.4.36 - 2026-10-21
### Added
- Notifications published to the Android app - the same ones as the desktop logged (last 100) and served by GET /api/notify long poll, setting notify_app
- The apk shows the notifications of the computer - channels per family, one group per session, tap opens it, POST_NOTIFICATIONS, boot / reconnect watch service, per-phone kinds in This device, the xcluster logo as status icon, large icon and accent

## v1.4.35 - 2026-10-21
### Fixed
- Terminal cursor flicker - a frame identical to the last one is no longer written (the timers hid and showed the cursor again every second), the window's terminal paints whole frames only

## v1.4.34 - 2026-10-21
### Added
- Jump to the start / end of a transcript - Shift+PageUp / Shift+PageDown and Ctrl+Home / Ctrl+End (keys transcript_top / transcript_bottom, palette, help, web page and apk), the end follows again

## v1.4.33 - 2026-10-21
### Added
- Archive one-shot sessions - session_spawn one_shot closes the session to the trash once its answer is relayed (setting archive_one_shot, on by default; kept when the user typed in it / shows it / it waits)

## v1.4.32 - 2026-10-21
### Added
- System prompts - dangerous aliases, never signal xcluster processes, rtk (global and sub-sessions defaults)

## v1.4.30 - 2026-10-21
### Fixed
- Terminal lag - a working session redrew the whole screen 25 times a second for a spinner that turns every 120 ms, 8 now (client CPU 50% -> 20%)

## v1.4.29 - 2026-10-21
### Fixed
- Question popups - Enter ticks a multi choice and never goes on, browsing between questions never changes a validated answer (cursor is not an answer), same in terminal / window / web / voice

## v1.4.28 - 2026-10-20
### Fixed
- Popups on phones and the apk - inside the visible viewport (dvh / visualViewport, safe areas, keyboard), buttons always reachable, 44 px targets, bars of the theme

## v1.4.27 - 2026-10-20
### Added
- Toolbox in the two system prompts - the MCP tools by family with when to use them, callbacks, what not to do (global); answers, popups, cluster commands (sub-sessions)
### Fixed
- The build of main - three hunks of 049ccc1 landed in the wrong functions (the resend of the unfinished prompts in close(), Session::unfinished inside stop(), replicaPatchUi after setUi), put back in place

## v1.4.25 - 2026-10-20
### Added
- Two settings for the system prompts of the global session

## v1.4.24 - 2026-10-20
### Fixed
- Task queue - a task to a missing session or after a failed one fails with its reason (error in task_list, told to its author), a global task is answered, finished tasks archived after 30 min

## v1.4.23 - 2026-10-20
### Fixed
- The global session got no reply for the first prompt of a spawned session nor for the turns woken up by a Monitor / background task - every end of turn (done, error, interrupted, exited) calls it back once

## v1.4.22 - 2026-10-20
### Fixed
- /clear kept the old conversation's tokens and cost in the session list - reset with the new conversation (the usage ledger keeps the spent ones)

## v1.4.21 - 2026-10-20
### Fixed
- /model and /effort - the apply popup showed nothing (stale replica state), a change while working lost the running and queued prompts

## v1.4.20 - 2026-10-20
### Added
- One provider setting for every session ([agent] provider)
### Fixed
- Session_send prompts arrived empty - the text given as prompt was lost; taken as text, an empty send refused

## v1.4.19 - 2026-10-20
### Added
- Settings Accounts & limits - every provider with its key / login state (store, replace or remove a key from the terminal and the window, never in config.toml), limits per day / week / month across the sessions (counted: keys or all, block or warn, warn share), the spending shown, enforced at send and warned once per window; [limits] and the session budget protected from the global session
- An indicator of how the session in focus runs - provider / model, api | auth | local, think <effort> - in the terminal, the window and the web page / app, and a popup with everything about it (/info, /status, Ctrl+K Session info: model, thinking, billing, folder, conversation, tokens, context, cost, limits, budget, account windows), never in the conversation
- Model / thinking policy - settings Model policy ([policy]: default model and thinking advised or forced, allowed ones, costly ones asked first), the global session sets the model and thinking of the sub-sessions (session_set_model, session_spawn under the default, /model /effort) under it, a costly choice asks the user in a popup on every interface (Allow / Deny, a notification) and the global session cannot answer it, the tool models_policy
- Question popups move like Claude Code - Tab / Shift+Tab and the arrows go to the next / previous question even when not answered (the selection kept), the header shows the questions answered / current / not answered, the review flags the ones left and Submit is refused (it takes you to the first one) until every question is answered, an answer given from the review goes back to it
- The global session routes the model and thinking of the sub-sessions by task difficulty - a routing guide always in its system prompt (cheap / balanced / premium, start low, never move a large session to a stronger model but open a sub-session with a short brief per sub-task) and a richer models_policy tool (tier, price, costly / allowed, the average turn cost of the user, efforts ranked, limits); the state of the providers read in a thread (a keyring read took seconds and blocked the core)
- The Stats session (F10, /stats, palette) - usage (cost and tokens today / 7 days / month and per day, by model and provider, sessions ranking, cache and thinking shares) and activity (core uptime and availability, working time, heatmap of the turns, tools and permissions, limits and errors) as display blocks refreshed in place every minute; the activity recorded in stats.jsonl (start, up, stop, tool, perm, limit, error) and the turn duration in the usage ledger
- The question popups answer at once (cursor, ticks and typed text shown here, the core told in the background in order), Submit / Esc like Claude Code even with questions left; modified function keys (Alt+F10, Ctrl+F5, Shift+F2...) read by the terminal; the model / think / mode / api|auth chips of the header are clickable, Billing: auth / api switch of a session (palette); the Stats and showcase sessions start on the smallest model with the lowest thinking
### Fixed
- The ! mode - a program that needs a terminal (vim, less, top, ssh, a REPL...) was run without one and spun for ever: it is now detected and the terminal interface hands it its terminal (taken back when it quits), the window opens a terminal emulator; the other commands run as jobs - a long one goes to the background after 8 s (/shells, /kill, Ctrl+K, its output and end told in the conversation) like the background shells of Claude Code; a stopped or timed out command kills its whole process group (nothing left running)

## v1.4.18 - 2026-10-17
### Added
- Hot update - a newer binary installed over the running one is offered in every terminal and window (Update / Ignore this version / Quit, the palette too); Update: a progress popup, the running turns end, the sessions saved, the core runs the new binary in place (same pid and arguments, the sessions resumed), its terminals and windows follow by themselves, the web pages reload; ::name completes the sessions (open and closed) to point at one, coloured like @files, the agents told; the markdown display blocks drawn like the answers (tables, code boxes); a form drawn as a form in the conversation (slots, (•) choices, yes-no, a click opens it there); an audio with its length and its progress (a click plays / stops)

## v1.4.17 - 2026-10-17
### Added
- The answers drawn from their Markdown in the terminal (code blocks boxed and coloured by language with a ⧉ copy, tables boxed, headings, bullets) and a rendering guide always in the system prompts (the display blocks for the global session); the clickable parts of the displays lit under the mouse and flashed when clicked, the form in a real popup; plugins and skills from sources (a repository, a folder, a .zip) listed, installed, turned on / off, removed - settings page and a browser of their files with previews; /usage /status /skills /mcp shown in a popup, never asked to the agent; /command and @files coloured in the prompt; multi choice: Enter validates (Space ticks), → goes to an answered question; the clicks on the displays reach the core again (wrong key of an interface); the showcase notifications shown even when notify is off

## v1.4.16 - 2026-10-17
### Fixed
- The Submit of the review of the questions drawn like Cancel (coloured text, no filled background that looked focused)

## v1.4.15 - 2026-10-17
### Added
- The Debug page is a showcase of everything the interface can show (31 display blocks with how this platform draws them, the questions / permission / progress / failure popups, states, notifications) in a showcase session that never sends anything to an agent; the review page of the questions (Submit / Cancel / back to edit) like Claude Code; the Service page of the settings merged into Interface / Voice; limits of the prompt history (1000) and of each transcript (25 MB); a Reconnecting popup (tries, next one, Retry now / Quit) when an interface loses its core

## v1.4.13 - 2026-10-17
### Added
- Debug mode ([debug] enabled / topics: core, interfaces, render, voice, service, web, platform -> debug.log, every process named, its platform first) and a richer Core card in Services (who started it, platform, memory, interfaces by kind, sessions working, in background since when, socket / log, debug; Keep / Leave background, Open its log, Open the debug log - never from the page); the questions of the terminal settings as popups (save the changes, a risky service action with what it does) with opaque text lines; the terminal given back clean (mouse, screen, cursor) even on a crash

## v1.4.12 - 2026-10-17
### Fixed
- The core kept in background no longer stops when its terminal quits - an interface sent its detach twice and the second one was taken for an interface coming back (the background cancelled, the core stopped, the turn interrupted): one detach per interface, a detach never counts as a return; the web access closed by the background opens again when an interface comes back

## v1.4.11 - 2026-10-17
### Added
- The question popup of the terminal wraps its options, descriptions, Other and chat (nothing cut), the answer on Other edited with a cursor, the answers kept per question (back / forward), Enter ticks in a multi choice, its "chat about this" in a frame of its own within the screen (scrolled: PgUp / PgDn, Ctrl+Up / Down, the wheel); quit with a session working: keep it running in background (the core goes on without interface, web closed, stops once every session is idle; opened again: attached) or stop everything ([ui] quit_background); the queued prompts of a Claude Code session given to claude after 1.5 s and taken at its next step ([sessions] queue_given); the rounds of a turn told in words, a picture a tool read or made opened from them; the side panels scrolled; a notification clicked raises the window (DBus activation token) or the terminal (wmctrl); the context window widened when a request is larger than told; the global session asks (AskUserQuestion) which session takes a request when in doubt; /pwd

## v1.4.10 - 2026-10-16
### Added
- Exact usage - the tokens of a turn with the API's breakdown (input, cache written 5 min / 1 h, cache read, output, thinking) in the panels and the snapshot, the usage of Anthropic from the transcripts of every Claude Code session of this computer (read as they grow without holding anything, a streamed message once, by day and model; equal to a reference on 11 208 real turns), the price of a model from [usage.prices], else learned from the cost Claude Code tells, else the public table (unknown: said), the windows of the account from the usage endpoint of claude.ai (5 h, 7 d, a model's 7 d, the extra usage; the token of Claude Code by a 0600 header file, never from the config, 60 s between reads), /pwd and :pwd (where the session runs, shown only); security audit: the keys of the pty written outside the screen mutex (a big paste never stalls its reader), the voice keys and the palette never from the global session or the page, the threads of the usage joined by the manager (ASan clean), a server ping keeps the terminal page's WebSocket alive in a background tab

## v1.4.9 - 2026-10-16
### Changed
- The terminal page over one WebSocket - the keys and the screen on one wss connection (no TLS handshake per key / read, TCP_NODELAY), the computer keeps the screen (its Vt) and sends only the rows changed when the terminal ends a frame (?2026l), the page draws only those rows, ping / fps in its bar, polling as a fallback; checked: the device's cookie and address (kicked: closed), the Origin, never the app, masked frames of 1 MB at most, 4 per device, 30 s of silence

## v1.4.8 - 2026-10-16
### Fixed
- The question popup of an agent shown again in the terminal and the window attached to the core (they read their own empty question, never the core's), Enter never taken for a paste when typed keys are handled in a burst (only text right after it is a paste), Enter on a completion that changes nothing sends

## v1.4.7 - 2026-10-16
### Fixed
- The voice shown again in the terminal and the window - an interface of the shared core showed its own idle voice: now a relay of the core's (listening, the live text, the sentences waiting and their countdown, the reading; F5 / send / drop / correct / mute run by the core), the voice bar with its buttons Send now / Drop / Correct, Enter on an empty prompt sends; the cursor of the prompt on the first cell of an image / pasted block (it was drawn on its "]")

## v1.4.6 - 2026-10-16
### Fixed
- Audit, passes 1 and 2 - the terminals of the page shared (a long poll never outlives its terminal, the pty killed before its fd is closed), the page emulator's reset then attributes, Tab and the paste keys in the terminal mode, a program run for a popup never reads the terminal (setsid -w, stdin closed), the ports checked (0-65535) and the integers, the page (its terminal too) never maps the computer, reads or rewrites a config file, exports out of .md / .txt, gives a hidden file as a context or a display, runs the shell when it is off - the core checks it, not only the page; the terminal page port in the Services tab; a phone: Enter in the prompt is a new line, the Send button sends
- Audit, third pass - the app shows the page of its computer only (any other link opens in the browser: its bridge ClusterApp never reaches another site)

## v1.4.5 - 2026-10-16
### Added
- Terminal mode - the terminal interface in the browser (a terminal page on [web] tty_port 2222 / tty_remote_port, a pty per device, a small VT emulator in the page, fullscreen with the keyboard locked, the rules of the page inside it, never the app) and in the window (-g --tty-mode, [ui] gui_mode = tty: a TermView on a pty, the same emulator in C++), vt-test

## v1.4.4 - 2026-10-16
### Added
- The hub as a graph moved and zoomed (a drag, the arrows, the wheel, a / e, two fingers) in the page and the window (a hub layout), its notes at the bottom
### Fixed
- The terminal no longer dies at the first !command (the shell asked for its aliases took the terminal: capture under setsid), the tailnet certificate got apart, [web] settings: the sections the page may change (none by default), the app: Chat = the last chat, This device (version, build, phone, Check for updates), the settings wide on a desktop

## v1.4.3 - 2026-10-16
### Added
- An app older than the one served blocked by an update popup (the app itself, the page inside it), checked at start, in front again and live
### Fixed
- Security audit, second pass - the API keys of the agents by a pipe (never a command line), a CSP nonce, constant-time compares, TLS without renegotiation, the file names of the downloads cleaned, install_package bounded, the programs run as the user confirmed, the app saving from the page only
- Security audit, third pass - the global session never writes a file but a .md / .txt out of the hidden folders, never gives a hidden file to a session or the page, rewrites the system prompts only when allowed (off); a big body with the cookie of a connected device only, 8 connections per address
- Security audit, fourth and fifth passes - a request of the control socket never stops the core, agent.extra_args protected, a key typed in the palette never shown, the global bypass mode documented

## v1.4.2 - 2026-10-16
### Fixed
- Security audit - the markdown link escaped whole, the protected settings refused to the global session, 64 web requests at once, the LAN lockout, HSTS, private folders, the app trusting the system or the pinned authority only

## v1.4.1 - 2026-10-15
### Added
- Sessions by hand - a project by its name, a right-click menu, delete for good asked
- Dangerous settings asked once at the save, a ⚠ mark next to them
- The web line at the bottom right, its public address, Ctrl+Q asks in the settings, a lit hover
- The search of the settings drawn clearer
- The Tasks session - todo lists, the task queue and the schedules, acted on by hand
- No prompt in the Tasks session, reached by the session switches; Ctrl+Q closes the settings without saving
- Send the next queued prompt now (F8, /now, a click), a core stopping no more taken for an older one
- The trusted and banned web devices listed and edited while the web access is closed
- What a setting needs and is missing told in red, installed in one step, listed at the save
- A progress popup for long operations (installs, the previous run restored), its steps and greyed log
- A failure popup (OK / Retry) for what the user did, the slow actions in a progress popup, the web from outside told as it is
- The Tasks session without the mouse (arrows, j / k, Tab by part, Enter), shown with no session too
- A Services tab in the settings (service systemd, web, core, voice heard live, MCP, outside) with their state and actions
- The real certificate of the tailnet served by its name (no browser warning), the authority of this computer for the LAN, told
### Fixed
- The face of the titles at once, the code copied in the web page, hover feedback
- The progress popups shown while the operations run, in a queue, the failure popup after them
- The Android app kept out of the status bar, the navigation bar and the keyboard (edge to edge)

## v1.4.0 - 2026-10-15
### Added
- `libutils`: Libutils v4.1.0, its Windows packages mingw64-libutils*; no leak at the quit of xcluster
- Prompt modes, !command in the shell and :commands like vim
- !command given to the agent or not, chosen after it ran
- C2dmp-hsm matching of the lists, the terminal kept in the foreground
- Search a setting by its name or its description, opened at its place
- The web line at the top again, devices with their ping, ban / unban, dangerous settings confirmed
- Another version running the core asked first (replace it or quit)

## v1.3.0 - 2026-10-15
### Added
- /model, /mode, /effort alone open a picker; a mode change no longer ends xcluster
- The short descriptions written by any provider, not only haiku
- "the global session answers" for the questions of an agent, by a key, a button or the voice
- "Chat about this" inside the question popups, the session untouched
- Few tokens between sessions (rtk), what the user reads unchanged
- Retry now and Continue as controls (F4, /continue, buttons, MCP)
- A model, mode or effort applied where you choose
- Several terminals and windows at once, all in sync on one core

## v1.2.0 - 2026-10-15
### Added
- File displays (open, download), a card under an answer naming files it made
- Where a session runs (folder, branch, computer, pid), its folder / a terminal there
- Why a turn waits, told under its step
- A short description under each session, the trash too
- Groups of the global session on several projects, parallel sessions, a bounded task queue, start over
- The web access beyond the LAN (tailscale, a port of the router), the app falls back on it
### Fixed
- The skills completed anywhere in the prompt, from the start
- A second xcluster told at once, nothing left behind
- A long line of the prompt wrapped, the web page and the app live

## v1.1.1 - 2026-10-14
### Added
- Notifications never twice (the one who sent the prompt is notified)
- Notified when something slow is ready
- The window restyled, one look with the web page
### Fixed
- Window cards, the app downloaded and notifying, notifications opening their session, steps by round

## v1.1.0 - 2026-10-14
### Added
- Completion like xstyle, permission modes, trash delete, global bypass
- Settings page like a BIOS setup
- Reopen a closed session key, Ctrl+B + arrows between sessions
- Prompt like Claude Code (@ files, / commands, completion, images, undo, stash, history)
- Queue kept by the cluster, multi-line prompt, search, external editor, help
- Vim mode, atomic pasted blocks, chafa preview, voice and Remote Control fixes
- Service, machine map, remote control in session, replies, schedules
- Model / effort, usage, history per session, clean quit, service logs
- Voice commands, vocabulary, window or terminal from the service
- Questions popup, files over MCP, speech model, voice stop, agents found
- Countdown paused while speaking, "." ignored, MCP cluster_info
- The live text of the voice shown by its end
- The engines of the voice chosen in the settings, local or free-tier APIs
- Web access from a browser of the same LAN, a 6-digit code, one browser at a time
- The web page with voice, read answers, completion and https
- Conversations of the other agents, fork, transcripts, contexts, edits, the safety check asked
- The questions of the sub-sessions on the global session, answered by voice too
- Rich displays in the transcripts (MCP session_display)
- 16 more displays, interactive (checklists, actions, forms, audio)
- An MCP page in the settings, tools on / off, custom servers
- Mouse clicks in the terminal
- The turn running in detail, the auto mode classifier without a verdict
- The icon with its faces, styled notifications
- Several web devices, approved by the host, trusted ones; notifications settings
- Https without the warning of the browsers (an authority of this computer)
- The web page much more interactive (views, board, hub, notifications, settings)
- The Android app (built here, served to the phones, updated from the computer)
### Fixed
- Settings saved with Ctrl+S, Esc asks to save the changes (y / n)
- A transcription waiting held while the user speaks, [voice] end_silence
- Web command readable, the MCP config of an instance its own
- The cursor of the prompt back in the terminal
- The wait of a turn explained, the web completion over the page

## v1.0.0 - 2026-10-09
### Added
- Run and drive several agent sessions in parallel
