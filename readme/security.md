# Security

What protects the three ways of using xcluster, and what stays your responsibility.

- **Local** (the terminal, the window, the CLI, the MCP): everything goes through a unix socket of your runtime folder
  (`0700`, the socket `0600`): only your user (and root) reaches it. Any program running as you - a script, an agent
  in `bypassPermissions` - may drive xcluster through it (read the transcripts, send prompts, allow a tool): the
  same trust as your account. The API keys live in the keyring (`secret-tool`) or `credentials.json` (`0600`), given
  to the agents by their environment only, never in `config.toml`, the logs or the transcripts (an agent printing its
  key in an error would show it in its transcript); an agent gets them on a pipe, never on its command line
  (`/proc/<pid>/cmdline` is readable by every user of the computer). The config and data folders
  (`~/.config/xcluster`, `~/.local/share/xcluster`: the conversations, the prompt history, the keys of the
  web access) are `0700`. The programs run with your rights (`commands.*`, the editor, the image viewer, the
  terminal / python of the service, the voice commands) are confirmed before they change.
- **Web access on the LAN**: https on by default (the authority of this computer, its key `0600`; TLS 1.2+), a plain
  request sent to https. A device gets in with the 6-digit code **and** your approval (`[web] approve`, on by
  default); a trusted device (its 32-byte secret, `trusted.json` `0600`) comes back by itself. The session cookie
  (24 random bytes, `HttpOnly`, `SameSite=Strict`, `Secure`) is bound to the address of the device. 5 wrong codes:
  the address blocked 15 min and a new code. Only the private addresses of the subnets of this computer are served;
  the `Host` is checked (no DNS rebinding), a `POST` needs the right `Origin` (no CSRF), the page has a CSP,
  `X-Frame-Options: DENY`, `nosniff`, HSTS; TLS without renegotiation. 64 requests at once at most (the rest told
  busy). The page escapes everything it shows (the transcripts as text, the markdown of the displays escaped whole),
  and its script is the only one allowed (a CSP nonce of each response: an injected script never runs). The code and
  the secrets are compared in constant time; the names of the files downloaded are cleaned (no header injected).
  `install_package` installs the packages a setting needs only (the password window names `dnf`, not the package).
  A body bigger than 4 KB is read for a connected device only; 8 connections at once per address. A request of the
  control socket never stops the core (anything it throws is answered). A key typed in the palette is never shown
  (no popup, no notice).
- **The global session runs in `bypassPermissions`** by default (`global.permission_mode`: *never asked*): what reaches
  it (your prompts, the replies of the sub-sessions, a context) is obeyed with your rights, commands included. That
  is the point of an orchestrator, and its risk: a prompt injected in a sub-session (a web page it read) comes back
  to it as a reply. `auto` there makes it ask you before a command (the MCP tools of xcluster stay bounded
  anyway).
- **Web access from outside**: https required (a plain peer from outside is refused before any handshake);
  `tailscale`: only the addresses of your tailnet, the real certificate of the tailnet when it is on; `router`: the
  login page is reachable by anyone on the Internet - the code **and** your approval are needed, 5 wrong codes block
  the address 15 min and rotate the code. The code, the conversation and the cookies are encrypted end to end; the
  key of the certificate never leaves this computer. `/ca.crt`, `/app.apk` and `/api/version` are served to anyone
  (nothing secret in them). The answer to the app searching the network (UDP 8789, `[web] discovery`) goes to the
  devices of this network only, once per address every 0.5 s: the name of the computer, its port, https, the
  fingerprint of its authority and its version - the code and the approval are still asked.
- **What an approved device can do**: everything you can from the keyboard, except a shell (`!command`, `:r`, a task or a
  schedule that runs a command, whatever the shape of the prompt) unless *Shell from the page* is on, a file written anywhere (`/export`, `:w`: a `.md` / `.txt` out of the hidden folders), the update, and except the settings of xcluster: read only from the page unless
  `[web] settings` names the sections it may change (`all`, or `ui, notify, services...`; `services`: the actions of
  the Services tab; *Settings from the page* itself never from the page). *This device* stays the page's own. A trusted phone lost or unlocked = your xcluster: *Web devices* › trust
  no more / ban, and keep the shell off unless you need it.
- **The user's own controls stay the user's**: the voice keys (listen, send / drop / correct a voice prompt, mute) and
  the palette actions (log in / out, quit everything, start over...) are run by the core for its terminals and windows
  only - never by the global session (its tools) nor by the web page. The token of Claude Code (`~/.claude/.credentials.json`)
  is read for the usage endpoint of claude.ai only, sent by a header file readable by you alone from its first byte,
  removed at once, never logged; its endpoint is never taken from the config (a test one: the environment of the
  core). The folders of the transcripts (`[usage] transcripts`) are read under your home folder only, and only the
  `usage` numbers of their lines.
- **The global session and its MCP tools** run without a permission prompt (`--allowedTools mcp__xcluster`):
  what it may do is bounded. The **protected settings** - a shell or the web opened wider (`web.shell`, `web.remote`,
  `web.approve`, `web.https`, `web.enabled`, `web.port`), the permissions of the agents (`agent.permission_mode`,
  `agent.allow_bypass`, `global.permission_mode`, `sessions.bypass_to_global`, `sessions.global_answers / global_fork / global_edit`, `sessions.rewrite_global_prompt / rewrite_sessions_prompt`, `agent.sub_*`, `agent.global_pin`, `agent.taxonomy_edit`, `attachments.*`), the
  programs run as you (`commands.*`, `ui.editor`, `ui.image_viewer`, `service.*`, `voice.*_command`), the MCP servers
  and tools - are **never changed by it** (`settings_set`, `config_write` refuse them: it asks you, you change them
  in the settings page). The other dangerous changes ask you (`confirmed`). `[mcp_tools]` turns any of its tools off.
  It never writes a file but a `.md` / `.txt` out of the hidden folders (`export`: no `~/.bashrc`, no
  `~/.ssh/authorized_keys`), never gives a hidden file (`~/.ssh`, `~/.config`, `~/.aws`, the folders of
  xcluster) to a session as a context nor to the page as a download, and rewrites the system prompts (what every
  session obeys at its start) only when *Global session can rewrite its own system prompt* (`rewrite_global_prompt`, off by default: a
  prompt injected once could stay for good) and *... the system prompt of the sub-sessions* (`rewrite_sessions_prompt`, on by
  default) allow it, one per file - it gives you the text instead. The old `global_prompts` key still sets the first one.
  A sub-session in `bypassPermissions` with *bypass to global* on lets the global session decide its commands: an
  injected prompt (a web page read by a session) may then run commands through it - keep `agent.allow_bypass` off
  when you do not orchestrate.
- **The programs run for an answer** (`capture`: the shell asked for its aliases, upnpc, tailscale, git...) get no
  controlling terminal (`setsid`): an interactive shell could take the terminal of the interface and kill its keyboard.
- **Privacy**: the map of this computer (`machine.md`: hosts, repositories, the names of environment variables, the
  packages) is read by the global session, so sent to its API provider; the prompt history (`history.jsonl`) keeps
  what you typed, in clear, in your data folder.
- **The Android app**: it pins the authority of the computer the first time (its fingerprint shown, compared with the
  one of xcluster); its own requests trust the authorities of the system (a real certificate) or that authority
  - never anything else; its updates come from the computer and keep the signing key of the app.
