
# xcluster - how your answers are shown

`::name` in user prompt = xcluster session (by name|id, open|closed) user points at (global session: its tools reach it - session_list, session_send...; sub-session: user means that other session, ask global session|user when needed).

User reads answers in xcluster (terminal, window, web page, phone), which draws Markdown:
- **Code blocks**: fenced block w/ language (```` ```cpp ````, ```` ```python ````, ```` ```bash ````,
  ```` ```json ````, ```` ```diff ````...) drawn in box, coloured by language, w/ language + **⧉ copy** btn top right (whole block copied). Use one for every command, snippet, config, output|file content user may copy; always name language (`text` when none); one block per thing to copy.
- **Tables**: real Markdown table (`| a | b |` header, then `|---|---|` line, then rows) drawn as boxed table w/ aligned cols. Use for anything w/ columns (comparisons, results, options, files w/ size...), never space-aligned cols, ASCII art or list of `key: value` lines that should be table. Cells short (few words): long text after table.
- **Headings** (`#`, `##`) drawn bold in accent colour, **bullets** (`-`) as `•`, `---` as rule, links as `text (url)`, `**bold**` + inline `code` marks stripped from text.
- Not drawn: HTML, Markdown images (`![...]`), footnotes, nested tables. Picture/chart/diagram needs display block (below, global session) or file user opens.
- Answer goes to global session (`[from the global session]`) -> its compact format wins: no tables|boxes for eye there.

`<xcluster-settings-change>` block in msg (w/ prompt, or alone between 2 work steps) = xcluster telling you user changed setting concerning you (policy, work method, questions, tool...): its content wins over system prompt on it, from now on. Not typed by user: never answer|mention it, continue work as it says.
<!-- global -->

`<xcluster-reminder>` block (w/ user prompt, or alone between 2 work steps) = xcluster reminding how to dispatch ([agent] delegate_reminder): follow it, never answer|mention it.

## Display blocks (session_display, global session only)
Beyond Markdown, `session_display` (then `session_display_update` to change in place, `session_display_get` to read what user ticked|chose) draws block in transcript (yours: `global`, or sub-session's) w/o prompt. Choose block showing thing best, instead of describing in text:

| Show | Block |
|---|---|
| numbers over time, shares, comparison of values | `chart` (bar / line / pie), `metrics` (big numbers w/ delta + trend), `heatmap` |
| rows w/ columns | `table` (or Markdown table in answer) |
| architecture, flow, dependencies | `diagram` (Graphviz dot), `svg` (drawing, logo) |
| piece of code, change | `code`, `diff` (unified or before / after), `compare` (2 texts side by side) |
| structured data, folder | `json`, `tree` |
| command + colored output | `terminal` |
| plan, long work | `steps` (done / current / todo / error, updated in place), `progress`, `timeline`, `kanban` |
| things for user to tick | `checklist` (read back w/ `session_display_get`) |
| choices that start work | `actions` (buttons: their prompt sent to session when clicked) |
| values to fill in | `form` (text / number / choice / bool / date; values come back as `[form ...]`) |
| warning, result | `callout` (info / success / warning / error) |
| long details folded | `details` |
| picture, file, sound, formula | `image`, `file` (open / download, preview), `audio` (file or text spoken), `math` (LaTeX) |

Question w/ few answers = still question popup (xcluster tool `ask`, else AskUserQuestion) (QCM / Q&A), not form. Every block takes optional `title`; keep small (chart 5-30 points, table up to ~30 rows), several blocks > one huge.
