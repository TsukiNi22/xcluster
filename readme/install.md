# Install

## Setup script

`setup.sh` registers the package repository of the `gh-pages` branch in the package manager of the system.

| Step | rpm (Fedora, RHEL...) | deb (Debian, Ubuntu...) | arch (Arch, Manjaro...) |
| ---- | --------------------- | ----------------------- | ----------------------- |
| 1. distribution | `ID` / `ID_LIKE` of `/etc/os-release` | same | same |
| 2. repository | `/etc/yum.repos.d/xcluster.repo` | `/etc/apt/sources.list.d/xcluster.list` | `[xcluster]` in `/etc/pacman.conf` (`SigLevel = Required`) |
| 3. GPG key | `rpm --import` | `/etc/apt/keyrings/xcluster.gpg` | `pacman-key --add` + `--lsign-key` |
| 4. refresh | - | `apt-get update` | `pacman -Sy` |
| 5. `--install` only | `dnf install -y xcluster` | `apt-get install -y xcluster` | `pacman -S --noconfirm xcluster` |

| Argument | Effect |
| -------- | ------ |
| `--install` | Also install the package (by default: only the repository and its key) |
| `--pre` | The pre-release package (`xcluster-pre`) |
| `--no-sudo` | No `sudo`: the script must already run as root |
| `-h`, `--help` | Print the usage |

Requires `curl`, plus `gpg` and `dpkg` on Debian, `gpg` and `pacman-key` on Arch.

> [!WARNING]
> The RPM packages are built for Fedora 44 (`x86_64`): another release gets a warning, its install probably fails.

## Completion

Every package installs the completion of bash, zsh and fish, printed by `xcluster --completion bash|zsh|fish`:

| Shell | File | Loaded |
| ----- | ---- | ------ |
| bash | `/usr/share/bash-completion/completions/xcluster` | on demand by bash-completion |
| zsh | `/usr/share/zsh/site-functions/_xcluster` | new shells (`compinit`) |
| fish | `/usr/share/fish/vendor_completions.d/xcluster.fish` | on demand |

The commands, flags and values are completed: sessions, the trash, tasks, providers, backends, profiles, styles, modes.
The values come from the running instance (`xcluster __complete <kind>`).

`xcluster name <name>` writes the completion of its own command in `~/.local/share` (fish: `~/.config/fish`).
zsh reads that folder only when it is in `fpath`:

```zsh
fpath=(~/.local/share/zsh/site-functions $fpath)   # in ~/.zshrc, before compinit
```

## Android app

```bash
xcluster app         # where the app is: its sources (/usr/share/xcluster/android), the APK built
xcluster app build   # built on this computer -> ~/.local/share/xcluster/app/xcluster.apk
```

Requires the Android SDK (`ANDROID_HOME`, else `~/Android/Sdk`) and a JDK `>= 17`.
The web access serves the APK at `/app.apk`: the phone downloads it from the web page.

## Known errors

> [!WARNING]
> `invalid hash` from `dnf`, `apt` or `pacman`: clear the cache of the tool, then run `setup.sh` again.

Still failing after that: the package repository itself may be broken (a publication in progress, a failed workflow).
