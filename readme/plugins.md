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
page `plugins_set` / `plugins_refresh` need `[web] settings` to allow `plugins`. Test: `tests/ui/plugins_sources.py`.

## The skills of the sessions

Every session (the global one and the sub-sessions) handles skills through MCP tools of xcluster:

| Tool | What it does | Asked first |
|---|---|---|
| `skill_list` | xcluster's skills, the user's (`~/.claude/skills`), the project's (`.claude/skills`), a plugin source's, the other agents': where, path, linked for | no |
| `skill_read` | its files and the text of one (`SKILL.md` by default), never a file out of the skill | no |
| `skill_check` | the Agent Skills format: `SKILL.md` and its `---` block (`name` = its folder, `a-z 0-9 -`; `description` 1024 at most), the files it names, its scripts | no |
| `skill_audit` | each line against rules (a script downloaded and run, a tree of the home removed, root, keys read and sent out, starting itself later, an encoded blob, a `SKILL.md` telling the agent to ignore its instructions or hide from the user), its permissions (setuid, writable by all, links out of it), its integrity (the files against what xcluster wrote: changed or added outside it): `danger`, `review` or `clean` | no |
| `skill_create` | a new skill in xcluster's folder (`SKILL.md` from name, description, body; other files; a `#!` script made executable), checked, audited, linked at once | no |
| `skill_write` | one file of a skill changed or added (not a plugin source's) | the user: Allow / Deny beside the diff |
| `skill_install` | from a folder, a `.zip` or a repository (`owner/repo`, an URL; `name` picks one of several): copied apart, checked and audited first | the user: Allow / Deny beside the audit |
| `skill_remove` | moved to `<data>/skills-trash/<name>-<time>`, unlinked | the user: Allow / Deny |

The answer of the user comes back to the session that asked as a message (`[reply] ...`). xcluster's skills live in
`[plugins] skills_dir` (empty: `<data>/skills`) and are **linked for each agent** of `[plugins] skill_links` (`claude`,
`codex` by default; `opencode`, `qwen`, `gemini`, `agents` for `~/.agents/skills`, or a folder): a link in its skills folder,
the same `SKILL.md` for all (opencode reads `~/.claude/skills` too); an agent not installed is left out, a name already used
there is left alone (told). Its links are put back at the start of the core and when these settings change, and taken
away once the skill, the agent or the folder goes. *Settings > Plugins* shows these two settings and a row per skill of
xcluster (the agents linked, its check and its audit; Enter: in full). Test: `tests/agent/skills_mcp.py`.
