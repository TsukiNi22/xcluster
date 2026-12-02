# Plugins and skills

Like the plugins of claude.ai: **sources** of plugins / skills (settings > Plugins: one row per source like the Services -
its counts available / installed / on, its last sync, paused or synced by hand; Enter / Open: its page in the Plugins browser;
*+ Add a source*; opened from there, Esc goes back to the settings; `[plugins] repos`) - a
git repository (GitHub `owner/repo`, an https or git URL), a folder of this computer, or a `.zip` - listed by the
core: a repository cloned (shallow), a `.zip` unpacked (again when it changes), a folder read in place, in
`<data>/plugins` (its index `index.json`). A source with **auto sync** (on by default, `[plugins.auto]`) is pulled at each
start of the core and every `[plugins] sync_hours` (24; 0: at the start only); off, only by hand (*Sync*). A Claude Code marketplace
(`.claude-plugin/marketplace.json`) offers its plugins, else the folders with a `SKILL.md` are skills.

What is ticked is installed by the core, for the sessions started after it: a plugin by `claude plugin marketplace
add` + `claude plugin install <name>@<marketplace>`, a skill by a link in `~/.claude/skills`; *All of a source* takes
every item (the new ones too); turned **off** (`[plugins.off]`): a plugin disabled, a skill unlinked, both still
installed; a **source turned off** (`[plugins.paused]`): every item of it off at once, kept installed, back as they were when
turned on again; unticked: removed - only what xcluster installed (a skill or plugin of the user of the same name is
never replaced: told). These settings are protected (never changed by the global session, a confirmation for the
sources: their code runs as you).

Like Claude Code, what comes from outside is told apart from your own: a plugin's skill is `/<plugin>:<skill>`, a skill of an
imported link is `/<link>:<skill>` (`<link>` = the slug of the source, `owner-repo`, shown in the browser and the settings
list); `/<skill>` alone still works when no other has the name (the prefix is dropped before the prompt reaches the agent,
which knows the skill under its own name). The completion of `/` shows the source of each entry in a badge.

The **Plugins page** (`/plugins`, the palette *Plugins*; terminal, window, web page and app) shows the **sources first**, each
with what it offers / has installed / has on, its last sync, its last commit (a repository: hash, subject, date; a `.zip`: its
date; a folder: its newest `SKILL.md`), its auto sync and whether it is on. A source opened shows its offer as a
**checklist**: tick several (or all), then install, remove, turn on or off the ticked ones at once; the source itself can be
synced now, installed or removed whole, turned off / on, its auto sync changed, or dropped (asked first). *Sync all* pulls
every source now; a source is added from a link, a folder or a `.zip` (asked first: its code runs as you).

| Terminal key | Sources | A source opened (its checklist) |
|---|---|---|
| ↑ ↓ PageUp PageDown Home End | choose | choose |
| Enter / → | open it | its files (tree + preview); `f` too |
| Space / `A` | | tick the one chosen (then the next) / all or none |
| `i` / `r` / `e` | install all of it / remove all of it (`r` twice) | install / remove / on-off: the ticked ones, else the one chosen |
| `u` / `U` / `s` / `p` | sync it / sync every source / auto sync on-off / source off-on | the same for its source |
| `a` / `d` | add a source (a path completed by Tab, a link; a file or folder **dropped** on the terminal) / drop it (`d` twice) | add a source |
| ← / Esc | close | back to the sources |

The tree of the files (▸ / ▾ folders, like nvim-tree) previews a file with its colours (its language; Markdown drawn:
front matter, headings, bullets, code blocks), PageUp / PageDown; the mouse too (a click chooses, a second opens / ticks).
The settings page keeps only the sources and the sync period. The control commands: `plugins` (the sources, their
counts, dates and items), `plugins_set` (several ticks / settings at once: `{"items": [{"table": "select" | "off" | "auto" |
"paused", "key", "value"}], "repos": [...], "sync_hours": N}`), `plugins_refresh` (`source`: one, empty: all); from the web
page `plugins_set` / `plugins_refresh` need `[web] settings` to allow `plugins`. Test: `tests/plugins_sources.py`.
