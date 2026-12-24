+++
title = "Permissions and models policy"
summary = "Permission modes, who may approve what, and the model and thinking policy the global session follows."
section = "concepts"
order = 110
keywords = "permissions mode auto manual acceptEdits plan dontAsk bypassPermissions model policy effort thinking costly routing advise force allowed"
+++

## Permission modes {#modes}

| Mode | Meaning |
|---|---|
| `auto` | the classifier of Claude Code allows the safe actions (default for new sessions: `[agent] permission_mode`) |
| `manual` (= `default`) | every tool asks |
| `acceptEdits` | file edits are accepted, the rest asks |
| `plan` | read only, a plan first |
| `dontAsk` | what is not allowed is denied without asking |
| `bypassPermissions` | never asks (default of the global session: `[global] permission_mode`) |

`Shift+Tab` cycles auto, acceptEdits, plan, bypassPermissions, manual; `/mode <mode>`, `xcluster mode <s> <mode>` or `session_set_mode` set one. Sessions are launched with `--allow-dangerously-skip-permissions` (`[agent] allow_bypass`) so bypass can be chosen later; the mode shown is the one Claude Code confirms. The other drivers start one process per turn, so their permissions follow the mode and cannot be asked live.

**Folder and extern modes.** A session keeps two modes: one for its own folder (`/mode-local`) and one for files outside it (`/mode-extern`, default `[agent] extern_mode = "auto"`); `/info` shows both. A safety check or a classifier without a verdict switches to `default` for that turn only: the saved mode never changes. In `bypassPermissions` the remaining safety checks are answered by themselves; in `auto` / `dontAsk` they go to the global session once each, several pending ones in one message.

xcluster's own tools (`mcp__xcluster__*`) never ask (3.6.0): every session's settings file holds `permissions.allow: ["mcp__xcluster"]`, and every live push of the tool manager carries it too, whatever the mode.

## Answering {#answering}

A pending permission is a popup on the session, a notification (with *Allow* / *Deny*) and a line in `session_status`. You answer with `Alt+Y`, `Alt+A` (always, keeps the rule) or `Alt+D`; the global session answers with `session_allow`. The reason of every permission is shown with it. In `auto` mode, when the classifier gives no verdict (a failure on its side) one counted line is shown, and after two in a row the session goes manual for the rest of the turn.

## Later: the pending list {#later}

*Later* on a question or a permission never blocks the chat (terminal: the key of the popup, *Later* in the window and on the page, or *Put on later* in Ctrl+K).

- A question of the tool `ask` returns at once: the agent treats it as half answered and goes on; what depends on it waits or takes a reversible default.
- An `AskUserQuestion` or a tool permission is answered *no* with why; the turn goes on.
- The popup goes to the pending list (a badge in every interface), with what was already answered. Open it any time (*Answer now*, `ask_open` in Ctrl+K) and answer it, all or in part.
- Answered later, the agent gets a message with the id and the question. A permission allowed later: the agent is told to run it again, unchanged, and it is accepted once.
- The list is kept over a restart, `/kill-session` and a compaction.

## Model and thinking policy {#policy}

The global session runs on `[global] model` / `effort` and **sets the model and thinking of the sub-sessions** by the difficulty of each task, within **Settings > Model policy** (`[policy]`, protected: it never changes them).

| Setting | What it does |
|---|---|
| default model / thinking | what sub-sessions start from |
| *How the default applies* (`model_mode`, `effort_mode`) | `free`: none, by the task; `advise`: the start, deviate for a reason; `force`: nothing else, other choices refused with the reason |
| allowed models / efforts | the only ones it may choose (a name or a part: `haiku, sonnet`) |
| ask before a costly choice | the **costly** models (`opus`, `fable`) and efforts (`xhigh`, `max`, and above): a question on every interface (Allow / Deny, a notification) |
| team of providers, roles, cross review, reviewer | several providers on one task and a second opinion on the changes: see [Team of providers and cross review](page:team-review) (off by default) |

Its system prompt always carries a **routing guide**: cheap model and low thinking for lookups and mechanical work, balanced for ordinary coding, premium and high thinking only for hard problems; start low and escalate on a real failure; never move a large session to a stronger model for one step (its whole context is re-read at the new price) but open a new sub-session with a short brief. The tool `models_policy` gives it your rules live: the models of its provider with tier, price, whether they are costly or allowed, and what a turn of each really cost you.

A costly choice returns at once as `asked`: the session keeps its model until you answer; Allow applies it and tells the global session, Deny keeps it and says why. These questions are yours alone. A change you make yourself (palette, `/model`, `xcluster model`) is never gated by the policy.

## Changing the model of a loaded session {#model-change}

The prompt cache belongs to a model: the next turn on another model reads the **whole context again**, written to its cache at full price. So a model changed while the context is still loaded (its cache alive, or a turn running) is **asked first**, in every interface: the popup tells how much (*84k tokens used by this session*, or the total of the *N sessions* of *every session*), **Cancel** is focused (a stray Enter changes nothing), **Change anyway** applies it. A cache already expired changes at once: everything is read again anyway.

A change of the model, the effort, the billing or a restart never sends a prompt again and never drops a running turn. On an Anthropic provider the model changes **live** (the same agent, from its next request). The effort, the billing, a model of another provider or one claude refuses live wait for the **end of the running turn**, then a new agent goes on with the same conversation; a prompt sent meanwhile waits and goes once to the new agent. The permission mode always changes live.

Header, lists, panels and every front-end show the model of the **latest request**. A model asked but not used yet reads *claude-opus-5-6 -> sonnet* until the first request of the new model. The cost of a running turn prices each request with its own model.

## Backends {#backends}

`--backend` and `[agent] provider` take `<provider>[/<model>]`: `claude` (default), `anthropic-api`, `ollama`, `openrouter`, `deepseek`, `kimi`, `zai`, `minimax` (Claude Code on an Anthropic-compatible endpoint), `openai` and `ollama-openai` (Qwen Code), `opencode/<provider>/<model>`, `codex`, or your own `[providers.<name>]`. The **claude** driver is the complete one: one process per session, live permissions, the MCP server, Remote Control. `xcluster auth list` shows what is ready. The cost shown for a non-Anthropic provider through Claude Code is a guess of claude and shown as `local / unknown`.

The models offered for Anthropic are the ones Claude Code tells at each start (ids, names, thinking levels), so a new model shows without a new xcluster; a thinking level its model has not is refused, and a non-Claude model behind Claude Code (Ollama, DeepSeek...) offers none. What a provider does not tell is shown as not available, never 0: Codex and Qwen Code tell no cost; the context window of Codex and the 5 h / 7 d limits of its ChatGPT plan come from its rollout after a turn; opencode, Qwen Code and API providers give no subscription limits. The **global session needs Claude Code** (its tools on the cluster, live permissions, resume): any claude-driver provider, not Codex, opencode or Qwen Code.
