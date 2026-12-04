+++
title = "Install"
summary = "Dependencies, packages (dnf, apt, pacman), build from source, the Android app and the first checks."
section = "guide"
order = 10
keywords = "rpm deb arch pacman dnf apt fedora debian ubuntu setup.sh cmake build apk android completion name"
+++

xcluster is one C++20 program (`xcluster`) plus a small wrapper for heavy commands (`xcluster-run`). Claude Code is the default agent: install and log in to `claude` first, xcluster drives it.

## Requirements {#requirements}

| What | Version | Fedora (`dnf`) | Debian / Ubuntu (`apt`) | Arch (`pacman`) |
|---|---|---|---|---|
| clang++, CMake | C++20, 3.20 or newer | `clang cmake` | `clang cmake` | `clang cmake` |
| [libutils](https://github.com/TsukiNi22/libutils) | 5.0.0 or newer | `libutils` | `libutils` | `libutils` |
| nlohmann/json | 3.10 or newer | `json-devel` | `nlohmann-json3-dev` | `nlohmann-json` |
| toml++ | 3.0 or newer | `tomlplusplus-devel` | `libtomlplusplus-dev` | `tomlplusplus` |
| OpenSSL (optional: https of the web access, microphone of the web page) | any | `openssl-devel` | `libssl-dev` | `openssl` |
| Qt6 Widgets (optional: the window) | 6.2 or newer | `qt6-qtbase-devel` | `qt6-base-dev` | `qt6-base` |
| chafa, ImageMagick (optional: images in the terminal) | any | `chafa ImageMagick` | `chafa imagemagick` | `chafa imagemagick` |
| an agent | | `claude` (default), `ollama`, `qwen`, `opencode`, `codex` | | |

The packages need none of the build tools: only the libraries. FTXUI (the terminal interface) is fetched by CMake at a fixed version when building from source: the first configure needs network access. Without Qt6 the window is not built (`--gui` says so) and the terminal interface stays.

## Packages {#distros}

The packages are published in a signed repository (RPM, DEB and Arch): `xcluster` (the optimized build), `xcluster-db` (debug) and `xcluster-as` (AddressSanitizer), each with a `-pre` channel for the pre-releases. `setup.sh` registers the repository and its key in your package manager:

```bash
curl -fsSL https://raw.githubusercontent.com/TsukiNi22/xcluster/main/setup.sh | bash -s -- --install
```

Without `--install` it only registers the repository; then install with your package manager:

```bash
sudo dnf install xcluster      # Fedora
sudo apt install xcluster      # Debian / Ubuntu
sudo pacman -S xcluster        # Arch
```

The binary goes to `/usr/bin`, with the completion for bash, zsh and fish; the updates come with the system ones. `--pre` selects the pre-release channel (`xcluster-pre`).

## From source {#source}

```bash
git clone https://github.com/TsukiNi22/xcluster.git
cd xcluster
cmake -S . -B build -DCMAKE_BUILD_TYPE=Optimized
cmake --build build --parallel 4          # ./xcluster at the root
cmake --install build --prefix ~/.local   # ~/.local/bin/xcluster + the completions
```

Build modes are `Debug`, `Asan` and `Optimized` (the default). Options: `-DXCLUSTER_GUI=OFF` skips the Qt6 window, `-DBUILD_TESTS=ON` builds the unit tests (`./unit_tests`). A build takes up to ~0.8 GB per compilation: the build bounds itself (`BUILD_MEMORY_MB`, 4 GB by default), keep `--parallel` limited on a small computer.

## The Android app {#apk}

The phone app is a thin shell around the web page of your own computer. `xcluster app build` builds it with the Android SDK and a JDK (no Gradle) and signs it with a key made once in `~/.config/xcluster/android/release.jks`: updates need the same key, keep a copy. `xcluster app` tells which version is built, and what the build still needs.

**It is built with the binary**: `cmake --install` (and `setup.sh`) builds it at the end when the SDK and a JDK are there (`-DXCLUSTER_APP=OFF`: not), and a core of a new version builds it in the background when it starts (`[web] app = false`: not). A key made by claude-cluster 1.x is kept.

```bash
xcluster app           # the APK built (its version), its sources, what is missing
xcluster app build     # built now -> ~/.local/share/xcluster/app/xcluster.apk
xcluster app install   # installed on the phone plugged in by USB (adb, USB debugging on)
```

Once the web access is open, the page offers the APK at `/app.apk`: *Install the app* in an Android browser, *Download the APK* elsewhere (*This device* in the settings). See [Notifications and the phone app](page:notifications-apk) for what it does and [Downloads](page:downloads) for the files.

## Check it works {#check}

```bash
xcluster --version
xcluster            # terminal interface in a terminal, else the window
xcluster serve      # no interface: driven by the commands and the MCP server
xcluster name xc    # optional: another name on this computer, and the command xc
```

Next: [your first session](page:first-session). If something fails, see [Troubleshooting](page:troubleshooting).
