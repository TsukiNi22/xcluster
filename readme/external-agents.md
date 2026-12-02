# Conversations of the other agents

The conversations of the agents of this computer opened outside xcluster (Claude Code: `~/.claude/projects`,
Codex: `~/.codex/sessions`, Qwen Code: `~/.qwen/projects`, opencode: `opencode session list`) are offered in the palette
(*Import a session from another agent…*: the agents with their count, then the conversations of one, imported when picked - not one
entry each in the palette), the web page (*Open a conversation of another agent*), `xcluster
external` and to the global session (MCP `external_conversations`). Opened, one becomes a session resuming it in its
folder: its transcript so far shown (the active branch of Claude Code), the same conversation goes on here. A
conversation of Claude Code used less than 2 minutes ago (maybe still open in a terminal) is opened as a copy
(`--fork-session`): the original stays untouched. The ones opened here are not offered again.
## Pin

A message or a display block of a transcript (a task list, a form, a steps block, a table, a note, any block, or a plain
answer) can be pinned: it stays at the bottom of the view of its session, just above the prompt, in a compact bordered
area (its title folds it, `Unpin` removes it, it scrolls inside when it is tall), whatever the scroll of the transcript.
One pin per session (pinning another replaces it). A live block (checklist, steps, progress, form) stays interactive and
is updated in place while pinned (`session_display_update`, ticking, submitting).

| Where | How |
|---|---|
| terminal | right click on a message / block (mouse), or Ctrl+K: `Pin the last answer`, `Pin: <block>`, `Unpin: <title>`; a click on the pinned title folds it, the wheel over it scrolls it |
| window | right click on a message / block: `Pin this ...` / `Unpin`; the title folds it, `Unpin` removes it |
| web page | right click (long press on a phone) on a message / block: `Pin` / `Unpin`; Alt+P: pin the last answer / unpin |
| MCP (global session) | `session_pin` (session, `display`: a display id or a block `{type, ...}` put in the transcript and pinned at once, or `index`: an entry of `session_transcript`; `title`), `session_unpin`, `session_pin_get` |
| control command | `xcluster` socket: `pin` / `unpin` / `pin_get` (a sub-session: its own view only, `origin: "sub"`) |

The pin is kept with the session (restart, archive / restore; `/clear` drops it), told by `session_list` / `session_status`
(`pinned`: kind, id, title), by Ctrl+K *Session info*, and sent to every interface. Settings (`[agent]`): `global_pin`
(the global session may pin on any session, default on) and `sub_pin` (*Sub-sessions can pin*: a sub-session may pin on
itself only, default on); the pin made by the user is always allowed.


- **Fork** (palette *Fork the session*, the web page, `xcluster fork <s>`): a copy of a session of Claude Code, its
  conversation so far, then each one goes its own way. The global session may do it only when allowed (settings page >
  Sessions > *Global session can fork*, off by default): to give a new sub-session the context of another one.
- **A context** (MCP `session_context`): the conversation of another session, of an agent, or a file, given to a session
  as a prompt it keeps for its next requests.
- **Edit** (MCP `session_messages` / `session_edit`, only when allowed: *Global session can edit*, off by default): the
  real conversation of an idle sub-session of Claude Code (what its model sees) rewritten - texts replaced, messages
  deleted (a tool call and its result together), its end cut; written as a new conversation next to the old one (kept),
  the session started again on it and its transcript shown again.
