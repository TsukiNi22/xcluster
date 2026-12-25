# Backends

`--backend` / `spawn --backend` / `[agent] provider` take `<provider>[/<model>]`. `[agent] provider` (settings page > Agent >
*Provider of every session*, applied at the next start) is the one of the global session, of every sub-session - the
existing ones too, moved to it at the start - and of the conversations opened with `session_import` / `external`; the
sessions of another driver (codex, opencode, qwen) keep their own. It replaces `[agent] default` and `[global] backend`,
still read when `provider` is missing:

| Provider | Driver | What | Credentials |
|---|---|---|---|
| `claude` = `anthropic` | claude | Claude Code, its own login (default) | `xcluster auth login anthropic` (= `claude auth login`) |
| `anthropic-api` | claude | Claude Code with an API key | key stored by `auth login` |
| `ollama` | claude | Claude Code on a local Ollama model (Anthropic API of Ollama) | none (`ollama serve`, `ollama pull <model>`) |
| `openrouter`, `deepseek`, `kimi`, `zai`, `minimax` | claude | Claude Code on an Anthropic-compatible endpoint | key |
| `openai` | qwen | Qwen Code on the OpenAI API | key |
| `ollama-openai` | qwen | Qwen Code on a local Ollama model (OpenAI API) | none |
| `opencode` | opencode | opencode and its providers (`opencode/<provider>/<model>`) | `opencode auth login` |
| `codex` | codex | OpenAI Codex CLI | `codex login` |
| own `[providers.<name>]` | claude / qwen | any Anthropic- or OpenAI-compatible endpoint (LM Studio, vLLM...) | optional key |
| `groq`, `deepgram`, `elevenlabs`, `cartesia` | voice | the engines of the voice (see [Voice](voice.md)), not agent backends | key |

```bash
xcluster auth list                 # every provider: ready or not, and why
xcluster auth login openrouter     # API key asked without echo, stored in the keyring (secret-tool) or credentials.json (0600)
xcluster auth logout openrouter    # key removed (login providers: their own logout)
```

The login state of each provider is asked once for every instance of the user (kept in the cache folder, no key in it) and again only
after a change: `auth login` / `logout`, a credential file of the agent written, the settings, a refused turn, the accounts page opened
or `xcluster auth list`, else every 30 minutes.

**Settings > Accounts & limits** (terminal, window, web page): every provider with its state (key stored / login done /
not ready and why) - Enter on a key provider asks its API key (without echo; the keyring, else `credentials.json`
0600; never `config.toml`), the row under it removes it; a login provider runs its own login. The **limits** are what
the sessions may spend *together* (the USD of the usage ledger): per day (since the local midnight), per week (the last
7 days), per month (since the 1st), each with its spending shown, **Counted** (`keys`: only what an API key is billed
for - a subscription costs nothing more per turn - or `all`), **Block at the limit** (the prompts refused, `send
--force` passes; or only warned) and **Warn at** a share of a limit (a notice and a notification, once per window).
`[limits]` and `[sessions] budget_usd` are protected: the global session never changes them.

> [!IMPORTANT]
> The **claude** driver is the complete one: one process per session, live permissions in the interface, the MCP
> server, Remote Control (only with the claude.ai login of Claude Code). The other drivers start one process per turn (the conversation is resumed with its id):
> their permissions follow the mode (`plan` read-only ... `bypassPermissions`), they can't be asked live.

> [!NOTE]
> Permission modes: the new sessions start in **`auto`** (`[agent] permission_mode`, the classifier of Claude Code
> allows the safe actions, like an interactive Claude Code); `[global] permission_mode` sets the one of the global
> session (default `bypassPermissions`: it never asks, applied at every start). The claude sessions are launched with `--allow-dangerously-skip-permissions` (`[agent] allow_bypass`):
> without it Claude Code refuses to switch to `bypassPermissions` later. The mode shown is the one Claude Code
> confirms; a refused change is shown as an error.

> [!WARNING]
> The cost shown for a non-Anthropic provider through Claude Code is a guess of claude (Claude prices): it is shown as
> `local / unknown`. A small local model may not follow the tools of Claude Code well (7B+ coder models recommended).
