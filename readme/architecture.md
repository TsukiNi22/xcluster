# How it works

**Several terminals and windows at once** (`[ui] shared_core`, on): the sessions live in a core of their own
(`xcluster serve --linger`, started by the first terminal / window, its log in `<data>/core.log`); every terminal
and window is an interface of it, all in sync (the same sessions, prompts, questions, notices; sent again only when a
session changed). Its first interface asks the previous run; closing one leaves the others (the core goes on), the last
one closed stops it (the service, when it runs, is the core and stays). The core gone (a crash): started again by its watcher (`[ui] restart_core`, on: a small process that only waits on the
core and starts it again with its sessions restored - from the binary on disk: a core that crashed while stopping for an
update comes back on the new version, never on the old one the watcher had in memory; 5 crashes in 10 minutes: no more
restarts; off: no watcher, an interface starts it again when it notices).
A session closed leaves every list at once, its agent stopped after; the version the interfaces wait on only grows (a `/clear` then a
`/close` never brings it back to a number already seen). Two prompts sent at once to one session from two interfaces: told on that session (a minute in its header)
and in the notices, the second one waits behind the first. Off: a second xcluster is refused, as before.

**Redraws** (terminal): an image is drawn when the state changed, 25 times a second while the prompt is typed or a text
is being revealed, 8 times a second while only a spinner or a popup turns (the spinners change every 120 ms: more images
were the same picture, ~2.5 times less CPU in a working session), once a second otherwise (the timers).

**Another version runs the core** (installed again while it runs, older or newer: its build is its version and the
date of its binary): a new terminal / window does not mix with it, it asks first (the terminal: a question, the
window: a dialog): **replace it** - the terminals / windows of the other version (the same install, the same socket)
and its core stopped (10 s, then killed), the sessions resumed by this version - or **quit**, nothing changed. The replace never
waits for the other version: what it has going is handed over first (`handoff.json`) - its web access open (opened again here), the
turns it runs (stopped, then continued by this version with a short note), the prompts of its queues (taken out of it, sent again in
their order) - and its watcher is stopped with it (it would start the old version again). **Force the switch** (`f`, the third
choice) waits for nothing: the turns it runs are stopped (continued by the new core), its background shells / agents stopped (their
sessions asked to run them again after the switch), then the old core is asked to update itself to this binary - its terminals and
windows follow it in place, an *Updating* popup on them meanwhile - or, still busy after 15 s, stopped by hand (its interfaces of the
same binary kept: they follow the new core by themselves). An
interface of another build is refused by a core (told on it: close it and open it again). Only through the local
socket of this user, never the network; the service, its MCP servers and the headless commands are left alone (the
service: `xcluster service restart`).

```
xcluster core (one per user: control socket; serve --linger, or the service)
├── Manager ── Session g (global) ── claude -p --input-format stream-json ... --mcp-config mcp.json
│          ├── Session s1 ── claude -p stream-json (permissions: --permission-prompt-tool stdio)
│          ├── Session s2 ── qwen -p ... -o stream-json -r <id>       (one process per turn)
│          └── Session s3 ── opencode run --format json -s <id>        (one process per turn)
├── Control (unix socket) <── headless commands, xcluster mcp (MCP server of the global session)
├── Voice ── voice-listen --json / voice-say
└── interfaces: terminals (FTXUI) and windows (Qt6) of other processes (sync: their state; their actions run here), the web page
```

- The MCP server of each session is a small binary of its own, `xcluster-mcp`, installed beside `xcluster`: a package or
  an install script ships both (and `xcluster-run`).
- Memory: a bounded tail of each conversation is kept (the rest is read from disk when scrolled, searched or exported), a
  front-end receives only what changed since its last sync, and restored sessions start their agent at their first prompt.
- The agents run through `env -C <folder> VAR=...` (provider environment), every pipe end of the cluster is
  close-on-exec: a session never keeps the pipes of another one.
- History: `~/.local/share/xcluster/logs/<id>.jsonl` (search, export, restore); `state.json` keeps the
  sessions (agent session id for `--resume`, cost, tokens), the trash, the tasks and the interface choices.
