+++
title = "Troubleshooting"
summary = "The usual problems and where to look: build, window, web access, certificates, voice, phone app, logs."
section = "guide"
order = 70
keywords = "troubleshooting problem error firewall port certificate warning qt window log debug reconnecting core claude missing voice apk update"
+++

## It does not build {#build}

- `find_package(utils)` fails: libutils 4.0.0 or newer is missing or too old; install it (see [Install](page:install)).
- FTXUI fails to download: the first configure fetches it (needs network); later builds reuse it.
- Too many compilers at once freeze the computer: use `nice -n 19` and `--parallel 2` at most.

## `--gui` says there is no window {#window}

The binary was built without Qt6 Widgets (or `-DXCLUSTER_GUI=OFF`), or there is no display. Install the Qt6 development package and build again; the terminal interface always works.

## The agent is not found {#agent}

xcluster launches `claude` (or `qwen`, `opencode`, `codex`) by the names in `[commands]`. Check `claude --version` and `xcluster auth list`: it says which providers are ready and why not. A provider with a key needs `xcluster auth login <provider>`.

## The web page does not load {#web}

- Is the access open? The bottom right of the interface shows `● web https://<address>:8787 · code ...`; `xcluster web` tells the state and why the outside is not reached.
- The firewall may block the port (`[web] port`, 8787): `firewall-cmd --add-port=8787/tcp`.
- The app does not find the computer (*Search this network* empty): the web access must be open, `[web] discovery` on, the phone on the same Wi-Fi, and UDP 8789 let in (`firewall-cmd --add-port=8789/udp`); a guest Wi-Fi often blocks broadcasts: type the address.
- The browser must have a private address of a subnet of the computer; a public name pointed at the LAN is refused by design.
- *Your connection is not private*: the certificate belongs to the authority of this computer. Trust it once per device from the login page (*trust this computer once*), or on this computer with `xcluster web trust-ca`.
- The code is rejected: 5 wrong codes block the address for 15 minutes and rotate the code; the new code is on the computer.
- Nothing happens after the code: the device waits for **your approval** on the computer (a popup and a notification with *Allow*).

## The voice does not work {#voice}

Run the palette action *Voice: what is missing*. The microphone needs https in a browser. `xcluster engines` tells which engines are ready. Nothing heard: the microphone may be muted or at volume 0 (the voice bar says it, with the command: [Muted microphone](page:voice#muted)). See [Voice](page:voice).

## The phone app {#apk}

An app older than the one the computer serves is blocked by a popup until updated (*Install*: it downloads `/app.apk` from the computer). No notification? Allow notifications (Android 13+) and *Keep running in the background* in *This device*; some vendors kill background services: allow the app to autostart. A computer that is off or out of the network cannot be reached; there is no Google push. See [Notifications and the phone app](page:notifications-apk).

## Reconnecting {#core}

A popup *Reconnecting* means the core was lost (killed, crashed, restarting): it retries 1, 2, 4... 10 s apart, starts the core again when it is gone and resumes the sessions. **Retry now** (`r` / Enter) or **Quit** (`q`). If another version runs the core (installed again while it ran) a new interface asks whether to replace it. A crashed core is normally started again by its watcher (`[ui] restart_core`, on) before you see anything; turned off, an interface starts it when it notices.

## After an update or a crash {#restore}

Since 3.5.0 the sessions come back by themselves after an update, a crash or a restart of the computer: the start menu and the restore question show only after a real *Quit* (`[ui] restore = never` keeps them closed).

Since 3.24.0 an update cuts nothing: each Claude Code agent is handed over to the new version as it is (its turn, background shells, Monitors, sub-agents, pending permissions and questions). It waits only for jobs and for agents that can not be handed over (the bar names them). The update from 3.23.1 or older is still done by the old version: it cuts once more.

## The global session lost its xcluster tools {#mcp}

Claude Code never starts a stopped MCP server again. Since 3.5.0 the core watches the one of the global session (it polls every 3 s): seen, then silent for 90 s while the agent runs, the global session is started again on the same conversation (at the end of its turn), told in its transcript; once per 10 minutes at most.

## Where the logs are {#logs}

| What | Where |
|---|---|
| core log | `~/.local/share/xcluster/core.log` |
| conversations | `~/.local/share/xcluster/logs/<id>.jsonl` |
| service | `xcluster service logs` (the journal of the user unit) |
| debug trace | `[debug] enabled = true`, then `debug.log` in the data folder |
| what failed | a popup *what you did, where it failed, the error* with **OK** / **Retry** |

A bug report can include the debug trace, the version and commit shown at the bottom of this site.

## Answers not translated {#translate}

Settings > *Language* shows the state of the view. `off: no local engine in ...`: the folder of [language] `mt_dir` (`<data>/mt` by default) needs `models/` with the engine (`bergamot-en-fr`...) and its Python (`venv310/` for Bergamot, `venv/` for the others). Without it, `hybrid` uses the model only, under its daily cap; past the cap, nothing new is translated until the next day. A text with code only, or already in your language, is never translated.
