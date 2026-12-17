+++
title = "Session trees and policies"
summary = "Global, sub-global, sub-session and annex: each global and the sessions under it form a tree, a policy decides who may act on whom, and a session can be promoted, demoted, moved or split."
section = "concepts"
order = 28
keywords = "tree trees kind global sub-global sub-session annex neutral scratch parent child session_policy parent-child cross-tree annex_to_global promote demote split reparent request_split orchestration ultra hybrid compact"
+++

## The kinds {#kinds}

Since 3.0.0 every session has a **kind** and, below the top, a **parent**:

| Kind | Parent | Children | What it is |
|---|---|---|---|
| global | none (a root) | yes | the top of a tree; `g` is the primary one (voice, remote control, global settings) |
| sub-global | a global or a sub-global | yes, any depth | a lead (`lead_spawn` makes one under the global that asked) |
| sub-session | a global or a sub-global | no | a worker |
| annex | none | no | on its own, outside every tree; the **neutral** session is one |

A global and everything under it is **one tree**. Trees are isolated from each other.

```text
global (g)                       global (other)        Annexes
├── sub-global · work            └── sub-session        ├── notes
│   ├── sub-session A                                   └── scratch (neutral)
│   └── sub-session B
└── sub-session C
```

Who becomes whose child:
- `session_spawn` of a session: the child of the session that spawned it.
- `xcluster spawn` run in a session's shell: the child of that session.
- A session you create in an interface: what the form says (an annex by default).

## Creating one (Ctrl+T) {#new}

The new session form (Ctrl+T in the terminal and the window, *New session* in the web page and the app) has a **kind** field (session (annex) / sub-session / sub-global / global). A **parent** chooser appears for a sub-session or a sub-global, listing the globals and sub-globals.

| Folder | Kind | Where it runs |
|---|---|---|
| empty | annex | a **neutral** session in a scratch folder of its own, `<data dir>/scratch/<id>` (a new one each time, kept when it closes) |
| empty | global | your home |
| empty | sub-* | the folder of its parent |
| given | any | that folder |

## Who may act on whom {#policy}

`[sessions] session_policy` (Settings > Sessions) decides which session may act on which other one. Acting means sending, reading a transcript, spawning, closing, setting the model / mode / permissions, tasks and pins, through the MCP tools and the `xcluster` CLI run in a session's shell. **You are never limited**, from any interface or from the CLI outside a session.

| Value | Allowed (each level adds to the one before) |
|---|---|
| `parent-child-strict` | a parent on its own children; a child only answers its parent (a message received, its reports) |
| `parent-child` (default) | the same, and a child may write to its parent first |
| `siblings` | also the sessions of the same depth in the same tree (cousins too) |
| `all-levels` | any session of the same tree |
| `cross-tree` | between trees too, globals included (what any session reached before 3.0.0) |

Reports and replies to a message always get through. A refused call says which policy refused it. From `siblings` on, a sub-session also gets the tools to see and write to the sessions it may reach (`session_list`, `session_status`, `session_read`, `session_send`).

`[sessions] annex_to_global` is what an annex may act on: `none` (default), `globals`, or `sub-globals` (the globals and the sub-globals). With `cross-tree` it has no effect: it is shown greyed with *already allowed by policy: cross-tree*.

> [!WARNING]
> **Breaking change of 3.0.0.** The default `parent-child` stops a session from acting on sessions outside its own branch. The global session no longer reaches the annexes you create in the interfaces. Set `session_policy = "cross-tree"` to keep the old behaviour.

## Promote, demote, move, split {#change}

| Tool (MCP) | CLI | Effect |
|---|---|---|
| `session_promote` | `xcluster tree promote <s>` | a sub-session becomes a sub-global (same conversation) |
| `session_demote` | `xcluster tree demote <s> [reattach\|close]` | a sub-global becomes a sub-session; its children go to its parent (default) or are closed |
| `session_reparent` | `xcluster tree reparent <s> [parent] [kind]` | a new parent, a kind change within the rules |
| `session_split` | `xcluster tree split <s> <name> <prompt>` | new children under a session, each with a written brief (no conversation fork) |
| `session_request_split` | | asked by a sub-session itself: its parent decides |

- Only the session's **parent**, the **global of its tree**, or you may call them.
- A busy session changes at the **end of its running turn**, never in the middle.
- `[agent] orchestration`: `ultra` applies them at once; `hybrid` and `compact` **ask you first** in a popup. You are never asked about your own changes.
- Limits are kept: `[global] max_leads`, `[global] leads`, `[agent] sub_spawn_cap`.
- The sessions concerned (the moved one, its children, its old and new parent) get a hidden note with their new place, their rights and their tools; it is not a turn of their conversation.
- xcluster **suggests** a split to the parent of a sub-session when its context is 70 % full, its turn runs for 45 min or 4 tasks wait for it (once per 6 h at most). It never splits by itself.

## In the interfaces {#views}

- **List and grid** (terminal, window, web page, app): one header bar per tree (the name of its global), the **Annexes** group always at the bottom, the neutral sessions at its end. The bars appear once there are two groups.
- **Graph**: one root per tree; the annexes in a separate *Annexes* group.
- **Kind badges** (3.5.0): an icon and a colour per kind - root `◆` gold, global `◈` teal, sub-global `◇` blue, sub-session `▹` grey, annex `◌` sand - before the name in the lists, a badge in the header.
- **Views shared by kind** (3.1.0): the panels of the side panel and the pinned item folded belong to a kind; changed on one session, every session of its kind follows, live. The work of a session (model, mode, folder, keep warm) stays its own.

## Migration {#migration}

`state.json` of an older version is placed once when it is read:
- the global stays a global;
- a lead becomes a sub-global of the primary global;
- a session spawned by a known session becomes its child;
- every other session becomes a sub-session of the primary global.

Nothing to do by hand. Only the `parent-child` default changes what is allowed (see the warning above).
