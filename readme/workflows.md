# Workflows

| Workflow | Runs on | Does |
| -------- | ------- | ---- |
| `Dispatch (CI/CD)` | push to `main`, tag `v*` | decides what runs, from the ref and the commit message |
| `Lint (CI)` | push to `main` | shellcheck, actionlint, xstyle (`-F major`) |
| `Unit Tests (CI)` | dispatch, always first | Debug build and `ctest` in the `unit-tests` image |
| `Build (CI)` | dispatch, no packages | Release build in the `ci` image, its outputs checked |
| `Build - Packages (CI/CD)` | dispatch, packages | RPM / DEB / Arch packages, signed, pushed to `gh-pages` |
| `Release - GitHub (CD)` | dispatch, a tag | GitHub release, notes from the section of the tag in `CHANGELOG.md` |
| `Docs - Pages (CD)` | push to `main` changing `docs/` | copies `docs/` to `gh-pages` (`docs/site` left out) |
| `Gate (CI)` | by hand | what a push does not run, nothing published: packages and their install, tests under sanitizers, the APK |
| `Sync Packages (CD)` | push to `gh-pages` | rebuilds the metadata and signatures of the package repository |

`Dispatch (CI/CD)` skips a push that only changes `*.md`, `*.txt` or `docs/`.
A `CMakeLists.txt` or a file of `cmake/` always runs it.

## Dispatch

| Push | Unit tests | Packages | Channel | GitHub release |
| ---- | ---------- | -------- | ------- | -------------- |
| tag `vX.Y.Z` | yes | yes | stable | yes |
| tag `vX.Y.Z-<suffix>` | yes | yes | `-pre` | yes, marked pre-release |
| commit with `[build]` | yes | yes | `-pre` | no |
| any other push | yes | no: `Build (CI)` instead | - | no |
| commit with `[ignore]` | no | no | - | no |

A stable tag needs its section `## vX.Y.Z - YYYY-MM-DD` in `CHANGELOG.md`.
A pre-release tag takes `## [vX.Y.Z-<suffix>]`, else the `## [pre-release]` section.

> [!NOTE]
> Only the 5 last versions of each `-pre` package stay in the package repository; every release stays.

> [!TIP]
> `[release]` only feeds the `notify-downstream` example of `dispatch.yml`, commented out until a repository needs it.

## Variables and secrets

| Name | Kind | Use |
| ---- | ---- | --- |
| `RUNNER` | variable | runner of every job (`gh variable set RUNNER --body <runner>`) |
| `GPG_PRIVATE_KEY` | secret | key signing the packages, in base64 |
| `GPG_KEY_ID` | secret | its id |
| `GPG_PASSPHRASE` | secret | its passphrase |

## Images

| Image | Used by |
| ----- | ------- |
| `ghcr.io/tsukini22/ci` | `Lint`, `Build`, `Build - Packages` (the build) |
| `ghcr.io/tsukini22/unit-tests` | `Unit Tests` |
| `ghcr.io/tsukini22/package` | `Build - Packages` (signing, repository) |
| `ghcr.io/tsukini22/git` | `Release - GitHub`, `Docs - Pages` |

The workflows install what the images lack: toml++, nlohmann/json, Qt6 Widgets and `python3-pyte` (the terminal checks).
