+++
title = "Prompt editing"
summary = "Esc to take back or rewind, the stash, history, the line editor keys, vim mode, pasted text and the prompt modes."
section = "concepts"
order = 130
keywords = "prompt editing esc rewind take back stash history vim line editor keys paste chips shell command vi commands queued"
+++

## Esc: take back or rewind {#esc}

One rule, chosen by what is going on (`[keys] take_back`):

- A **queued** prompt goes back to the editor, removed from the queue. A Claude Code session takes the queued prompts in the running turn, like the queue of Claude Code (`[sessions] queue_given`): kept and editable while the agent only writes, given to it as soon as one of its tools runs, taken at its next step - `auto` (the default): every one waiting at once when they go together (from the same one, short, room in its context, no compaction running), else one a step; `one`: one a step; `step`: every one at once - (shown `↳ given`, no longer taken back, out of the queue once its transcript says it took them: a quit or an update stopping the turn sends again only the ones it had not taken, never one twice); `end` holds them until the end of the turn.
- Only **your** queued prompts come back to edit: one queued by the global session, another session, a task, a schedule or a form stays in its place (`↑` and `Esc` pass over it to your previous one, its line says who sent it). `F8` sends the first one now, a click on any line sends that one, the others keep their order. `[sessions] queue_protect = false` (Settings > Sessions) treats every queued prompt as yours.
- A turn **running** (or waiting on a permission): `Esc` `Esc` (the first `Esc` says so) interrupts it and only that prompt is taken back - never `↑`, which takes back only a queued prompt: it leaves the conversation (claude goes on from the message before it) and its text returns to the editor to be edited and sent again (`prompt taken back`).
- **Nothing running, empty prompt**: the **rewind chooser** lists the prompts of the conversation, newest first, each with its time, first line and the size of its answer; `↑` / `↓` choose, Enter goes back to just before it (the prompt returns to the editor, later messages leave the conversation the agent resumes from), the `Cancel` row or Esc changes nothing. A line shows what will be dropped. `/rewind` opens it too. Never while a turn runs.
- **Nothing running, a prompt being written**: `Esc` `Esc` clears it.

What a rewind removed is kept in `rewind/<session>-<time>.json` of the data folder (claude's own transcript is never touched, so the old conversation can be resumed at its old leaf); with `[ui] stash_rewound = true` the dropped prompts also go to the stash.

**A command of the agent goes first.** `/compact`, `/init` or any command of Claude Code starts its message, in the global session too. The notes xcluster adds to a prompt wait for the next one. The agent runs the command instead of reading it as text.

**A costly `/compact` asks first** (3.5.0). It reads the whole context again outside the cache: its cost (tokens, and the API price when known) is told each time; above 2x a normal prompt now, a popup offers *Cancel* (first) or *Compact now*.

## Commands and skills of the same name {#same-name}

The completion of `/` lists every command and skill with its source (`local`, `built-in`, a plugin, an imported link). When two have the same name - xcluster's `/context` and the agent's, your skill `export` and xcluster's `/export` - both are listed, and the one you choose keeps a hidden id after its name: invisible tag characters that the cursor and Backspace treat as one block with the last letter. The core then runs xcluster's command or sends the agent's command / the skill to the agent; the id is removed before anything reaches the agent or the transcript. A `/name` typed by hand stays xcluster's command. Later in the prompt, the commands which only act as its first word are greyed at the bottom (`start of prompt only`) and Enter alone sends the prompt.

Each entry also tells what picking it costs, in a second badge (its legend under the list, in the tooltip of the window):

| Badge | What it means | Entries |
| ----- | ------------- | ------- |
| `local · 0 tok` | xcluster alone: no token, the session not woken | every command of xcluster but the six below |
| `agent · 0 tok` | the agent's CLI answers without its model | the agent's own `/context`, `/cost`, `/status`, `/todos`, `/release-notes`, `/mcp`... |
| `tokens` | a turn of the model | the skills and plugins, the agent's `/compact`, `/init`, `/review` and any command not listed; xcluster's `/continue`, `/retry`, `/now`, `/keepwarm`, `/schedule`, `/describe` |

## The stash {#stash}

`Ctrl+S` puts the prompt aside and clears the editor, `Ctrl+P` takes the last one back, `Ctrl+L` opens the **list**: newest first with time, first line and the session it was written in. Enter loads one into the session in focus and removes it from the stash (with a prompt already written: *Replace* - the one being written goes to the stash -, *Append* or *Cancel*); `Del` / `x` removes one (`u` undoes); `X` clears all in two steps. The stash is global (`stash.json` of the data folder, over restarts): at most `[ui] stash_max` (10); when full `Ctrl+S` refuses and nothing is lost (`stash_full = drop_oldest` makes room instead). Limits: 256 KB a prompt, 4 MB in all.

## History {#history}

`↑` / `↓` move by **visual row** in a wrapped prompt, keeping the column; on the first or last row the **history** of the session shows, never looped; what you were writing is kept while browsing. Each prompt shows with its own images and pasted texts only (its chips): those of the prompts browsed before never stay, and back on the prompt being written only its own are there. `Ctrl+R` opens the history list (type to filter, `Tab`: every session). It keeps the newest 1000 prompts (`history_limit`) with their images and pasted texts.

## Line editor keys {#keys}

The prompt and every popup that takes text (the *Other* answer, the chat of a question, forms, setting values, filters, rename, describe, cd...) use the same line editor:

| Keys | Action |
|---|---|
| `←` `→`, `Ctrl+←` `Ctrl+→` / `Alt+b` `Alt+f` | a character (an emoji, an accent: one cell), a word |
| `Home` `End` / `Ctrl+A` `Ctrl+E`, `Ctrl+Home` `Ctrl+End` | the line, the text |
| `Backspace` `Delete`, `Ctrl+Backspace` / `Alt+Backspace` / `Ctrl+W`, `Ctrl+Delete` / `Alt+d` | a character, the word before, the next word |
| `Ctrl+U` / `Ctrl+K`, `Ctrl+Y` | to the start / end of the line (kept), put it back |
| `Ctrl+Z` / `Ctrl+Shift+Z` | undo / redo |
| `Shift` (+ `Ctrl`) + arrows / `Home` / `End` | select; typing replaces the selection |
| `Ctrl+Shift+C` / `Ctrl+X` / `Ctrl+Shift+V` (`Ctrl+V`) | copy / cut / paste (bracketed paste too) |
| mouse | click places the cursor, drag selects, double click takes a word |

Words and the kill ring work in the prompt where no `[keys]` action uses the key; a password is typed blind. `Ctrl+E` edits the whole prompt in your editor (`[ui] editor`, else nvim, vim, vi, `$VISUAL`, `$EDITOR`, emacs -nw, nano). **Other** and the chat of a question are this same editor, right in their popup: all of the above (pictures, blocks, completion, colours, `Ctrl+E`).

## Vim mode {#vim}

`/vim`, the palette or `[ui] vim = true`: the prompt starts in Insert, `Esc` goes to Normal (`h j k l`, `w b e`, `0 ^ $`, `gg G`, `f t F T`, `x X s S D C`, `dd cc yy`, operators with motions, `p P`, `u` / `Ctrl+R`, counts, `v` / `V` visual). In Normal, Enter sends.

## Pasted text and chips {#paste}

A paste of more than `[ui] paste_lines` (3) lines or `paste_chars` (800) characters is one `[Pasted text #N +L lines]` block, sent, stashed and edited (`Ctrl+E`) as its full text. Images pasted from the clipboard are `[Image #N]`, saved by content so the same image is one reference. A chip per image or pasted text sits above the prompt: hover shows it, click puts it back, right click opens an image in the viewer of the desktop. `Backspace` on a block removes it whole. Every paste (a block or a short text) is **told to the agent**: it gets it between `<pasted>` and `</pasted>`, while you see the plain text in the prompt, the transcript and the history (two invisible marks). A command pasted at the start of an empty prompt (`!`, `/`, `:`) keeps its mode.

**A prompt sent keeps its special parts a little apart** in the transcript (terminal, window, web page): its `/skills` and `/commands` that exist, its `@files`, `::sessions`, `#labels` and `$categories` (a category or tag of the sessions), `[Image ...]` and `[Pasted text ...]` in a shade of its colour and underlined (dotted on the page), what was pasted in a shade of its colour only, its `` `code` `` set apart like code. The prompt being typed and the fields of the question popups show the same colours, and `#` completes the tags of the sessions, `$` their categories. The session keeps where the pastes are with the entry (its log), so it stays after a restart.

**A `::name` or `::id` of a session is a link** in the prompts and answers of the transcript (terminal with the mouse on, window, web page, Android app) when it points at a session, open or closed; an unknown name stays text. Hovering it (a long press on touch) shows its card from what the core already holds, no model call: name, id, state, category and tags, summary, last activity, folder, model, turns. A click shows that session; a closed one is restored after a confirmation (terminal: a second click within 5 s).

**Groups.** `::sub-session`, `::sub-global`, `::root`, `::global`, `::here` and `::annex` point at the sessions of that kind seen from the one you write in; `::-group` means the other ones, `:::group` every one of the cluster. The completion shows how many sessions each group holds. A bare `s4` or a former name in an answer is shown as `::name (s4)`, a link that follows renames.

**A prompt sent stays as it was written**: its pictures are `[Image #N]` (not their path) and a paste longer than `paste_lines` / `paste_chars` is its `[Pasted text #N +L lines]` (a shorter one stays inline), in every interface. The mouse on one previews it - the picture (terminal: in a corner of the transcript; window: a tooltip; web page: a thumbnail), the first lines of the text - and a click opens it: the picture in `[ui] image_viewer` (else the desktop's program; a new tab on the page), the whole text in a popup (`Copy` in the window and on the page). The agent still gets the pictures and the whole texts.

**`[I` / `[T` typed by hand** (terminal, window) propose the pictures - those of the prompts sent and the newest of your pictures folder and its screenshots folders - and the texts pasted in the prompts sent, the newest first: the one chosen (`Enter`, `Tab`, a click) becomes its `[Image #N]` / `[Pasted text #N]` block. Nothing chosen: what you typed stays plain text, even a whole `[Image #1]`.

**A big paste takes time: its popup tells where it is.** A terminal gives a paste character by character, and `Ctrl+V` reads the clipboard in the background: past 0.4 s the popup *Importing...* shows its size so far and its steps, and the screen goes on. A text over 64 MB is cut, and told. A paste is **never keys**: with a popup of keys open (a device asking to connect, the map of this computer...) it is refused with a note, never its answer; the letters of a paste are never the keys of a popup over the screen.

**`Ctrl+V` pastes what the clipboard holds**, and says why when it cannot: a picture is an `[Image #N]` block; files copied in a file manager are attached (a picture as a block, another file as `@path`; a folder's path is pasted); a text is pasted. An empty clipboard, a type that is none of these, a missing `wl-paste` (or `xclip` on X11) or a failed read gives one line saying so, and nothing is put in the field. In a field of a question, what is attached is stored with the session asking and sent by its path; the chat about a question takes text only.

**Unsent prompt**: what you typed and did not send is kept (a moment after each change and when you quit) and comes back at the next start, even after a crash; sending or clearing the prompt removes it. The terminal and the window save it in `drafts.json`, the web page and the app in their browser. The stash is saved too (`stash.json`) and tied to its session like the history: the prompts of the session first in its list, the newest of the session taken back first. A prompt taller than its box keeps one line visible above and below the cursor.

## The helper chat: `?` {#helper}

A line starting with `?` is **not sent to the session**: it opens the helper, a chat of its own beside the sessions, and `?why is s4 waiting` asks it at once. `?` alone, `Alt+C` (`[keys] helper`), `Ctrl+K` *Helper chat* and `/helper [question]` open it too, in the terminal, the window and the web page. Type `\?` to send a prompt of the session starting with `?`.

It helps you with your question or idea, critically: it questions your choices and does not agree just to agree. It **only reads**: the state of the sessions, their transcripts, the search, settings, tasks, schedules, usage, skills, docs and files; it cannot send, spawn, close, change a setting or run anything, and the core refuses such a command from it. No session ever sees this chat. Its `Read` is denied on `credentials.json`; with a provider other than Claude it has only the summary of the sessions, no tool.

`Esc` closes the panel (an answer on its way goes on), the conversation is kept, also across a restart, one for every interface, until `/clear`. Its `/` commands are its own: `/clear`, `/model` (shown, or set for this chat: `/model sonnet`), `/help`. The model is `[helper] model`, empty: the one of the chat about a question (`[sessions] chat_model`, else a small one). Each answer shows its tokens and cost; a question is one process of its own, so it costs like a short turn.

## Improve the prompt {#improve}

Before sending, `Alt+I` (`[keys] improve`), `/improve`, `Ctrl+K` *Improve the prompt* or the **✨** button next to the field (window, web page, phone) has the helper model rewrite what you wrote: same meaning, mistakes fixed, the goal, the details and the expected result made explicit; it invents no requirement. It reads the prompt and the end of the conversation, nothing else. **It never sends anything**: sending stays your own key.

The panel shows yours and the rewrite side by side: **use it** (`Enter`; `Ctrl+Z` gives yours back), **use it and improve further** (`M`), **again** (`R`), **in English** (`T`, off by default; `/improve en [text]` asks it at once) or **keep yours** (`Esc`). `/improve revert` gives your original back, even after accepting; `/improve show` reopens the last result. A real doubt may come as a question popup first; the rewrite follows your answers.

Kept exactly as written, never given to the model: code blocks and inline code, `@files`, paths and links, `::sessions`, `#labels`, `$words`, images and pasted blocks, a leading `/command` or `?`. A rewrite that loses or changes one of them replaces nothing. A `!` or `:` line, an empty field or more than 40 000 characters is never rewritten. The model is the one of the helper chat (`[helper] model`); its cost is shown in the panel.

## Prompt modes {#modes}

A first character changes what the prompt does: `!<command>` runs your shell in the folder of the session (the output goes in the conversation and is given to the agent with your next prompt if you agreed: *this time / always / not this time / never*; a command over 8 s goes to the background as a shell `b1`, listed by `/shells` with the agents and shells of the session, `/jobs` listing what runs in every session; `F7` / `Alt+B` opens the background work of the session by kind - agents, shells, monitors and wake-ups, heavy jobs: `↑` `↓` choose, `Enter` or a click the details, `s` stops one after a confirmation, `Esc` back); `:s/old/new/` rewrites your last prompt; `:r <file>` / `:r !<command>` reads a file or output into the prompt; `:w`, `:e`, `:q`, `:qa`; `:set key=value`; `:g/text/` searches. `@` completes files, `/` commands and skills, `::` sessions. From the web page and the app `!` is refused unless `[web] shell = true`.

A first `/` shows the command mode while a command read only at the start still matches (the local commands of xcluster, the built-in commands of the agent): the sign `/`, the command name in colour, its arguments dimmed after it and, before the target, the label of the completion list - `command · local · 0 tok` (green), `agent · 0 tok` (accent) or `tokens` (yellow), and plain `command` while the name is being written. A path, an unknown word or a skill gives the normal prompt at once. The text sent is unchanged.
