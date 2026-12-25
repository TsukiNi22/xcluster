+++
title = "FAQ"
summary = "Short answers: data and privacy, agents and models, access from outside, platforms, and common questions."
section = "resources"
order = 30
keywords = "faq questions privacy data license mit ollama windows mac iphone free outside bypass tokens cost"
+++

## Data and privacy {#privacy}

**Does xcluster send my data anywhere?** No telemetry. The only network traffic is what you start: your agents talk to their provider (Anthropic, OpenAI, Ollama on your machine...), the optional voice APIs (`groq`, `deepgram`, `elevenlabs`, `cartesia`) you configured, the usage endpoint of claude.ai read with your Claude Code token, and the web access you opened. This documentation is served by your own computer and uses no external resource.

**Where are my conversations?** On your computer, in the agent's own store and in `~/.local/share/xcluster/logs/`. See [Data formats](page:data-formats).

**What does the global session read?** The map of your computer (`machine.md`) is read by it and therefore sent to its API provider; the prompt history keeps what you typed in clear in your data folder. See [Security](page:security#privacy).

**Is it GDPR compliant?** The GDPR governs the processing of personal data by a controller. xcluster is software you run yourself: its data stays on your computer, there is no service of ours that receives it, so it does not apply to xcluster itself. It still applies to what you do with the providers you connect.

## Agents and models {#agents}

**Do I need Claude?** No: Claude Code is the default and the complete driver, but Ollama (local), Anthropic-compatible endpoints, OpenAI-compatible ones (Qwen Code), opencode and the OpenAI Codex CLI work too. The global session needs a claude-driver provider.

**Why does the global session run in `bypassPermissions`?** It orchestrates: asking before each tool would defeat the purpose. The tools it holds are bounded and the protected settings are out of its reach; you can set `[global] permission_mode = "auto"` to have it ask. See [Permissions](page:permissions-models).

**How much does it cost?** xcluster is free (MIT licence); the models cost what their provider charges. The *Tokens*, *Cost* and *Usage* panels and `/usage` show it (`/usage`: scopes inside each other - the session asking (named), this run of xcluster (every session of this instance since its core started), this instance (every run of it), xcluster over every instance of the computer - and by window of the account - tokens, the ones the limits count, the estimated cost and the share of the 5 h / 7 d windows, in a table with round corners and a gauge for each window - then a compact table by instance, the main one and the independent ones, stopped ones too, with a total under a rule that stays in sight while its rows scroll when there are too many; closed or archived sessions, Claude Code outside xcluster and what was spent from another computer, as a % only, have their own rows, so the rows add up to the total; the popup scrolls with the arrows, PgUp / PgDn and the wheel), `/context` the context of a session in a popup (a gauge coloured by its level, what fills it part by part, the tokens and cost of its turns; `/context all` or Tab: every session of this instance, the global one and its sub-sessions, side by side with their sum), and `[limits]` caps it per day, week and month.

**Where do my tokens go?** `/tokens` (palette *Token statistics*, `xcluster tokens`, the MCP tool `token_stats`, the Stats session with `F10`) splits them today / 7 days / 30 days / lifetime: by kind (input, cache written, cache read, output, thinking), by origin of the turn (your prompts, the communication between sessions, the callbacks of xcluster, the keep-warm wake-ups, the compactions, the turns the agent starts itself), by part of the context (system prompt, tools, MCP, memory, skills, messages), by tool (built-in, MCP, xcluster's MCP, skills, agents), by session, model and day, with the heaviest turns and the hot spots (what weighs most and what would spend less). The Stats session adds **Features** (each xcluster tool, skill, palette action and `/command` used over 7 / 30 days, the never-used ones) and **Bypasses** (polls, heavy commands outside the queue, turns without a list, code done directly). `/tokens export pdf` (or `md`, `html`, `json`, `rtk`) writes a report to `~/.local/share/xcluster/exports/`.

## Using it {#using}

**Category or tag?** One category per session (its primary label), several tags. Both live in the [taxonomy](page:taxonomy).

**How do I start over?** Palette *Start over*: every sub-session goes to the trash, queued tasks stop and the global session gets a new conversation. *Wipe everything (sensitive)* keeps nothing: sessions, trash, history and the conversations Claude Code kept of them overwritten with zeros, then removed.

**A session is stuck.** `Ctrl+C` stops the turn (the prompt empty: a prompt written is cleared first). It always ends: a turn the agent does not end within 5 s leaves the session idle, the line saying why. An agent that answered nothing: interrupt once more, it is stopped, and the next prompt starts it again on its conversation. F4 (`/retry`, `/continue`) retries a failed turn with its reason, or goes on after your interrupt. It shows one line (`↻ Retry · reason`, `▸ Continue`), its whole text in the details. A turn ended normally offers neither. A session that exited is started again on its conversation. An agent deaf to the interrupt: `/kill-session` (or `/kill-session <name>`) stops it by force and keeps the session open, its conversation, draft and queue; the queue is held until your next prompt or `/continue-work`. The heavy jobs of `xcluster-run` started inside its shell stop with it (the line tells how to start them again), the ones of the core go on, and a detached process is listed, not killed. The state line says what runs (a compaction, an API retry) rather than only *waiting for the model*.

**Can two sessions share a folder?** Yes; they are independent processes, so they can step on each other's files like two terminals would. Use a fork, a worktree or one session per folder.

## Access from outside {#outside}

**Can I use it from my phone away from home?** Yes: `[web] remote = tailscale` (recommended: nothing is opened to the Internet) or `router`. The Android app follows by itself. See [Interfaces](page:interfaces#web) and [Security](page:security).

**Is there an iPhone app?** No: the web page works in the iPhone browser, with the certificate steps shown on the login page.

## Platforms {#platforms}

**Which systems?** Linux: Fedora and Debian / Ubuntu are documented. The window needs Qt6, the voice its local tools, the phone app the Android SDK at build time.

**Where do I report a bug?** On the repository, with the version and commit shown at the bottom of this page and, if useful, the debug trace (`[debug] enabled = true`).
