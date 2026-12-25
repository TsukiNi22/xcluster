# xcluster

<p align="center">
  <img alt="Version" src="https://img.shields.io/github/v/release/TsukiNi22/xcluster">
  <img alt="CI" src="https://github.com/TsukiNi22/xcluster/actions/workflows/dispatch.yml/badge.svg">
  <img alt="Last commit" src="https://img.shields.io/github/last-commit/TsukiNi22/xcluster">
  <img alt="License" src="https://img.shields.io/github/license/TsukiNi22/xcluster">
</p>

> [!TIP]
> Documentation [TsukiNi22/xcluster](https://tsukini22.github.io/xcluster/docs/) (v3.23.0): guide, concepts, reference, security (EN / FR).

Runs many Claude Code sessions at once: terminal, window, web page or phone.
A **global session** drives the others through its MCP server, by text or voice.

> [!IMPORTANT]
> Formerly `claude-cluster` of [ai-utils](https://github.com/TsukiNi22/ai-utils), history kept.
> The 2.0.0 renames its command, folders and variables: nothing of the old name is read.

### Table of Contents
 - [Features](#features)
 - [Dependencies](#dependencies)
 - [Packages](#packages)
 - [Quick Setup 1 (All)](#quick-setup---1-all)
 - [Quick Setup 2 (Limited)](#quick-setup---2-limited)
 - [Usage](#usage)
 - [Development](#development)
 - [Workflows/Release](#workflowsrelease)
 - [License](#license)

## Features
- **Sessions:** many Claude Code sessions per project, each with its queue, trash and costs.
- **Global session:** spawns, prompts and steers the others through its own MCP server.
- **Session trees:** globals, sub-globals, sub-sessions and annexes, with a policy of who may act on whom.
- **Interfaces:** terminal, Qt6 window, web page on the LAN, Android app.
- **Backends:** Claude Code by default; Ollama, Qwen Code, opencode and Codex too.
- **Voice:** push-to-talk, always on or a wake phrase, spoken answers.
- **Work queue:** tasks with dependencies, schedules, an orchestrator for the heavy jobs.
- **Shell aliases:** each alias of your shell kept, bypassed or refused for the agents.
- **Tool manager:** each MCP tool and skill on, off or hidden until named, live.
- **Duplicate skills:** same skill listed twice found, one copy kept.
- **Usage:** tokens weighed like the limits, burn rate, usage per account.
- **Autonomous mode:** sessions go on while you are away, a recap when you are back.
- **Translated view:** answers in English, read in your language (local engine or a small model).
- **Helper chat:** `?question` asks a read-only helper beside the sessions.
- **Improve the prompt:** `Alt+I` rewrites it clearer, before / after, never sent.

## Dependencies

> [!CAUTION]
> This project's license does not apply to the content of the dependencies used by `xcluster`.

| Name + Link | Status | Last Update |
| ----------- | ------ | ----------- |
| [libutils](https://github.com/TsukiNi22/libutils) | ![CD - Dispatch](https://github.com/TsukiNi22/libutils/actions/workflows/dispatch.yml/badge.svg) | ![](https://img.shields.io/github/last-commit/TsukiNi22/libutils) |

Build requirements (only needed for the [Quick Setup 1](#quick-setup---1-all)):

| Name | Version | Fedora (`dnf`) | Debian/Ubuntu (`apt`) | Arch (`pacman`) |
| ---- | ------- | -------------- | --------------------- | --------------- |
| `clang++` / `cmake` | C++20 / `>= 3.20` | `clang cmake` | `clang cmake` | `clang cmake` |
| `libutils` | `5.x` (`>= 5.0.0`) | `libutils` | `libutils` | `libutils` |
| nlohmann/json | `>= 3.10` | `json-devel` | `nlohmann-json3-dev` | `nlohmann-json` |
| toml++ | `>= 3.0` | `tomlplusplus-devel` | `libtomlplusplus-dev` | `tomlplusplus` |
| [FTXUI](https://github.com/ArthurSonzogni/FTXUI) | `6.1.9` | fetched by CMake | fetched by CMake | fetched by CMake |
| `python3` | `>= 3.11` | `python3` | `python3` | `python` |
| Qt6 Widgets **[OPTIONAL]** | `>= 6.2` | `qt6-qtbase-devel` | `qt6-base-dev` | `qt6-base` |
| OpenSSL **[OPTIONAL]** | any | `openssl-devel` | `libssl-dev` | `openssl` |
| `ccache` **[OPTIONAL]** | any | `ccache` | `ccache` | `ccache` |

At run time:

| Name | Needed for |
| ---- | ---------- |
| `claude` (default), `ollama`, `qwen`, `opencode`, `codex` | the agents of the sessions (one at least) |
| `chafa` / ImageMagick **[OPTIONAL]** | image previews in the terminal |
| `voice-listen` / `voice-say` **[OPTIONAL]** | the voice (palette: *Voice: what is missing*) |
| Android SDK + JDK `>= 17` **[OPTIONAL]** | the phone app, built with the binary (`cmake --install`, a core of a new version, `xcluster app build`) |

## Packages

> [!NOTE]
> Every package has a pre-release/unstable version named `<package_name>-pre`.
> The `-pre` packages are marked as obsolete by any release/stable package of the same version or higher.

| File Name | Content |
| --------- | ------- |
| `xcluster` | Install the default package (`xcluster-op`) |
| `xcluster-op` | Executables compiled with the optimization options |
| `xcluster-db` | Executables compiled with the debug options |
| `xcluster-as` | Executables compiled with the asan options |

> [!WARNING]
> The three variants install the same `/usr/bin/xcluster`: only one of them at a time.

Each one holds `xcluster`, `xcluster-run`, the sources of the Android app and the completions of bash, zsh and fish.
Built as RPM (Fedora), DEB (Debian/Ubuntu) and Arch (pacman) packages.

## Quick Setup - 1 (all)
> Setup into `/usr/local` (or `~/.local`)

### Clone the repository
```bash
git clone https://github.com/TsukiNi22/xcluster.git
cd xcluster
```

### Build & install
```bash
export BUILD_DIR=build
cmake -S . -B $BUILD_DIR -DCMAKE_BUILD_TYPE=Optimized
cmake --build $BUILD_DIR --parallel $(nproc)                       # ./xcluster and ./xcluster-run at the root
sudo cmake --build $BUILD_DIR --target install --parallel $(nproc) # /usr/local/bin/xcluster + the completions
cmake --install $BUILD_DIR --prefix ~/.local                       # or without root: ~/.local/bin/xcluster
```

> [!NOTE]
> At most `BUILD_JOBS` compilations run at once, from `BUILD_MEMORY_MB` (4096 by default).

## Quick Setup - 2 (Limited)
> Setup into `/usr`

> [!WARNING]
> Restriction: `fedora-based (rpm)`, `debian-based (deb)`, `arch-based (pacman)`

Every package repository of TsukiNi22 at once, with [my-universe](https://tsukini22.github.io/my-universe/):

```bash
curl -fsSL https://tsukini22.github.io/my-universe/install.sh | bash -s   # then: sudo dnf install xcluster (apt / pacman)
```

Or only the one of xcluster, no clone needed. The script:
1. adds the package repository of the `gh-pages` branch;
2. imports its GPG key;
3. installs `xcluster` (with `--install`).

```bash
curl -fsSL https://raw.githubusercontent.com/TsukiNi22/xcluster/main/setup.sh | bash -s -- --install
```

or with `wget`:

```bash
wget -qO- https://raw.githubusercontent.com/TsukiNi22/xcluster/main/setup.sh | bash -s -- --install
```

| Argument | Effect |
| -------- | ------ |
| `--install` | Also install the package |
| `--pre` | The pre-release package (`xcluster-pre`) |
| `--no-sudo` | No `sudo` (the script already runs as root) |

The steps by distribution and the known errors: [readme/install.md](readme/install.md).

## Usage

> [!IMPORTANT]
> Requires an agent in the `PATH`: `claude` (default), `ollama`, `qwen`, `opencode` or `codex`.

```bash
xcluster                                # terminal interface in a terminal, else the window
xcluster --gui                          # the window (Qt6)
xcluster --tty --layout grid            # the terminal, sessions in a grid
xcluster --backend ollama/qwen3-coder   # backend of the new sessions for this run
xcluster --demo                         # fictional projects and sessions: nothing real, nothing spent
xcluster serve                          # no interface: driven by the commands below and the MCP server
xcluster list                           # sessions of the running instance: state, backend, tokens, cost
xcluster send <session> <text...>       # a prompt to a session (queued while it works)
xcluster web on                         # web access on this LAN: its address and its code
xcluster app build                      # the Android app, built on this computer (else: at the install)
xcluster app install                    # the Android app put on the phone plugged in by USB (adb)
xcluster name <name>                    # the name of xcluster here: shown everywhere, a command of its own
xcluster docs search <words>            # search the online documentation
xcluster --help                         # every command and flag
```

| Key | Action |
| --- | ------ |
| Ctrl+K | command palette (every action) |
| Ctrl+T / Ctrl+W | new session / close it (to the trash) |
| Ctrl+G | the global session |
| F2 | layout: list, grid, graph |
| F9 / F1 | settings / every key |

### Sub-docs

| Sub-doc | Content |
| ------- | ------- |
| [usage](readme/usage.md) | launch, headless commands, keys, completion, documentation |
| [prompt](readme/prompt.md) | files, commands, history and editing of the prompt |
| [attachments](readme/attachments.md) | files, images and photos sent with a prompt |
| [backends](readme/backends.md) | providers and models of the sessions |
| [global-session](readme/global-session.md) | its MCP tools, models, sub-globals, team of providers and cross review, image generation, work method, jobs |
| [interface](readme/interface.md) | notifications, start menu, supervisor, demo, views, statistics |
| [voice](readme/voice.md) | listening modes, wake phrase, spoken answers |
| [displays](readme/displays.md) | code blocks and tables drawn in the transcript |
| [updates](readme/updates.md) | a newer xcluster installed over the running one |
| [plugins](readme/plugins.md) | sources of plugins and skills, the skills of the sessions (create, audit, install, linked for every agent) |
| [external-agents](readme/external-agents.md) | conversations of the other agents, pins |
| [web](readme/web.md) | web access on the LAN, terminal mode |
| [orchestrator](readme/orchestrator.md) | the resource orchestrator of the heavy jobs |
| [security](readme/security.md) | what protects each way of using it |
| [service](readme/service.md) | background state, the background service |
| [configuration](readme/configuration.md) | settings page, profiles and `config.toml` |
| [architecture](readme/architecture.md) | the core, its front-ends, several windows |
| [install](readme/install.md) | setup script, completion, Android app, known errors |
| [workflows](readme/workflows.md) | CI/CD workflows, images, secrets, releases |

## Development

```bash
make                                                      # configure & build into build/
export BUILD_DIR=build
cmake -S . -B $BUILD_DIR -DCMAKE_BUILD_TYPE=Debug         # Debug build (-g -ggdb3)
cmake -S . -B $BUILD_DIR -DCMAKE_BUILD_TYPE=Asan          # AddressSanitizer build
cmake -S . -B $BUILD_DIR -DXCLUSTER_GUI=OFF               # without the Qt6 window
cmake --build $BUILD_DIR --target release                 # Debug, Asan & Optimized builds
cmake --build $BUILD_DIR --target package_release         # RPM / DEB / Arch packages of every variant
cmake --build $BUILD_DIR --target get_unregistered_files  # .cpp files missing from the SRC list
xstyle --rtk -r . -e build,_deps,third_party -F major     # the style check of the CI
```

| Path | Content |
| ---- | ------- |
| `src/cluster/` | core: sessions, MCP server, web access, voice |
| `src/cluster/ui/` | front-ends: terminal (`Tty.cpp`), window (`Gui.cpp`) |
| `src/run/` | `xcluster-run`: a heavy command waits for its slot |
| `include/cluster/` | headers |
| `templates/` | default `config.toml`, prompts (compressed), web pages |
| `templates/source/` | readable sources of the prompts |
| `android/` | sources of the phone app |
| `tests/` | `ctest` checks and the scripts run by hand |
| `cmake/` | package scripts, generators of the build |
| `docs/` | documentation site: `docs/site/` sources, built pages |

> [!NOTE]
> Every new `.cpp` goes in the `SRC` list of the `CMakeLists.txt` (`get_unregistered_files` lists the missing ones).

> [!IMPORTANT]
> The prompts in `templates/*.md` are generated: edit `templates/source/`, then run `compress.py --config templates/source/compress.json build` ([ai-utils](https://github.com/TsukiNi22/ai-utils) `scripts/compress`). The test `compress_sync` fails when they drift.

### Unit tests

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTS=ON
cmake --build build --parallel $(nproc)
(cd build && ctest --output-on-failure)   # the line editor and 7 isolated checks of ./xcluster
tests/session/name.sh                             # any other script of tests/ (python3 tests/<name>.py), on ./xcluster
```

### Documentation

```bash
python3 ~/.claude/skills/better-html-doc/scripts/build_site.py --site docs/site --out docs --version 3.3.1 --split
python3 ~/.claude/skills/better-html-doc/scripts/check_site.py docs   # links, anchors, both languages
node ~/.claude/skills/better-html-doc/scripts/test_search.js docs     # every page found by its title
```

The engine is the `better-html-doc` skill of [ai-utils](https://github.com/TsukiNi22/ai-utils); the built pages of `docs/` are committed.

### Pre-commit hook

```bash
git config core.hooksPath .githooks   # once per clone: xstyle on the staged lines, a major issue refuses the commit
git commit --no-verify                # skip it once (or XSTYLE_HOOK=0 git commit ...)
xstyle --fix --staged                 # fix what can be, then git add -u
```

## Workflows/Release
### Workflows
- `Dispatch (CI/CD)`: on each push to `main` or tag `v*`, picks the workflows to run.
- `Build - Packages (CI/CD)`: signed RPM / DEB / Arch packages on the `gh-pages` repository.
- `Docs - Pages (CD)`: publishes `docs/` at https://tsukini22.github.io/xcluster/docs/.

Every workflow, the images and the secrets: [readme/workflows.md](readme/workflows.md).

### Pre-Release (unstable)
A tag `vX.Y.Z-<suffix>` (ex: `v2.0.1-pre`) or a commit containing `[build]`.

### Release (stable)
A tag `vX.Y.Z` (ex: `v2.0.0`) with its section in `CHANGELOG.md`: stable packages and a GitHub release.

## License
[MIT](LICENSE)
