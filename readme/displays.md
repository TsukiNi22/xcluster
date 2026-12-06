# Rich displays

The answers of every agent are drawn from their Markdown in the terminal: a fenced code block (```` ```lang ````) in a
box coloured by its language, with its language and a **⧉ copy** at its top right (clicked: the whole block copied);
a Markdown table as a boxed table; headings, bullets and rules; the `**bold**` / `` `code` `` marks taken out. A guide
of these renderings is always added to the system prompt (`templates/rendering.md`, from the binary: the
`global.md` / `sessions.md` of the user are copies never refreshed), with the catalogue of the display blocks below
and when to use each one for the global session only.

The global session puts a display in the transcript of a session (a sub-session, or its own) without a prompt (MCP
`session_display`, control command `display`): its agent never sees it, the user does. `{type, title?, ...}`:

| Type | Fields | Terminal | Window | Web page |
|---|---|---|---|---|
| `markdown` | `text` | headings, bullets, code (its marks out) | rendered by Qt | rendered |
| `table` | `columns`, `rows` | a box, its columns cut to the room | an HTML table | a table |
| `chart` | `kind` (bar, line, pie), `labels`, `series` [{name, values}] | bars, sparklines, shares in % | drawn (QPainter) | SVG |
| `image` | `path` (read here, 4 MB) or `data` + `mime`, `alt` | colored blocks (chafa) | the image | the image |
| `diagram` | `dot` (Graphviz) | colored blocks | its PNG | its SVG |
| `svg` | `svg` (a drawing, a logo) | colored blocks | the drawing (Qt SVG) | the drawing (an image: no script) |
| `callout` | `level` (info, success, warning, error), `text` | colored, an icon | a colored box | a colored box |
| `progress` | `value`, `max`, `label` | a bar of blocks | a bar | a bar |
| `code` | `code`, `language` | framed lines | preformatted | preformatted |
| `diff` | `diff` (unified) or `before` + `after`, `file` | +/- colored | colored | colored |
| `json` | `data` (a value or a JSON text) | an indented tree (Ctrl+O: deeper) | colored lines | folding tree |
| `tree` | `path` (read here: depth 3, 400 entries, its git state) + `depth`, or `root` | ├── └──, changed files colored | the same | the same |
| `terminal` | `output` (its ANSI colors: 16, 256, 24-bit), `command` | its colors, the last 30 lines | its colors on dark | its colors on dark |
| `checklist` | `items` [text or {text, done}] | ☑ / ☐, palette: Tick | ticked by a click | checkboxes |
| `steps` | `steps` [text or {text, state: done, current, todo, error}] | ✔ ● ○ ✗ | the same | the same |
| `timeline` | `tasks` [{name, start, end}] (YYYY-MM-DD or numbers) | Gantt bars | drawn | SVG |
| `kanban` | `columns` [{name, cards}] | columns side by side | columns | columns of cards |
| `actions` | `buttons` [{label, prompt, session}] | [ label ], palette: Action | buttons | buttons |
| `form` | `fields` [{name, label, type: text, number, choice, bool, date, options, value, required}], `submit` | its fields, a form popup (a click, the palette) | a dialog | a form |
| `details` | `summary`, `text` | folded (Ctrl+O) | folded (Ctrl+O) | `<details>` |
| `compare` | `left` / `right` {title, text}, or `before` + `after` | two columns, the lines that differ colored | two columns | two columns |
| `metrics` | `items` [{label, value, unit, delta, trend}] | ▲ ▼, a sparkline | tiles | tiles, a sparkline |
| `heatmap` | `rows` [[n]] + `xlabels`, `ylabels`, or `days` {YYYY-MM-DD: n} (a calendar) | colored cells | drawn | SVG |
| `audio` | `path`, or `text` (spoken by the voice of the settings) | ♪, its length, a bar of its progress, palette: Play | ▶ (played here), its length | a player |
| `math` | `latex` | Unicode (∑ xᵢ² ≤ √(π)) | the same | the same |
| `file` | `path` or `paths` (relative: the folder of the session) | a line per file, a click opens it | its preview, Open / Folder / Save as | its preview, Download / Open (the app: saved in Download/xcluster) |

An answer of an agent that names files it made (png, pdf, zip, apk, docx...: existing files) gets their `file` card
under it by itself; the web access serves the files of a display only (`/api/file`).

Each display gets an `id` (given back): `session_display_update` replaces it in place (steps going on, a checklist, a
progress), `session_display_get` reads its state. The user acts on them: a checklist item ticked, an action clicked (its
prompt sent to its session, default the one shown; by voice, its label said), a form sent (its values typed, then sent
to the global session as `[form "<title>" (<id>) filled by the user] {...}`), an audio played (control command
`display_act`, the palette, the links of the window, the web page).

In the terminal, every clickable part of a display (a button, a checklist item, an audio, a details, a file, the
⧉ copy of a code block) is lit under the mouse and flashes when clicked. An audio shows its length (read from its
headers: WAV, MP3, Ogg Vorbis / Opus, FLAC, M4A; else `ffprobe` when installed) and, while it plays, ⏸ and a bar of its
progress (its length still unknown: a dot going back and forth); a click plays it, a click again stops it. A form is drawn as a form in the
conversation (a slot per field, `(•)` choices, `☐` / `☑` yes-no, `[ ▶ Fill the form ]` / `[ ✓ Submit ]`); a click on a
field opens its popup on that field (a choice or a yes-no clicked: set at once). The popup: a wide slot per
field, ↑↓ / Tab between the fields, ←→ through the choices, Space for a yes / no, a click on a field or a choice, Enter
to the next field then Submit (Ctrl+S at once), Esc to cancel; its values are sent typed (numbers, booleans).

The pictures of the terminal need `chafa`, the diagrams `dot` (Graphviz); a display is kept in the log of the session
(searched and exported as text), the web page gets its picture once (`/api/display`).
