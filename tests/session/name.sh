#!/usr/bin/env bash
# Regression test: the name of xcluster on this computer (xcluster name, [ui] name) - its command (a link in ~/.local/bin) and its
# completions made, the ones of the previous name removed (only what xcluster made: a file of someone else kept), a name refused (a command
# that exists, a file not made by xcluster, odd characters, the word default), the default name again; the core applies a name written in
# config.toml and its web page shows it. Isolated (own HOME / XDG folders / config / data / socket / port).
# Usage: tests/session/name.sh [path/to/xcluster]   (default: <repository>/xcluster)
# shellcheck disable=SC2319 # the $? given to check is the result of the condition before it, on purpose
set -u   # xstyle: ignore-file SH-STRICT (no -e: a failed check is reported, the others still run; no pipefail: a check greps the output of a command that fails on purpose)
BUILT="$(realpath "${1:-$(dirname "${BASH_SOURCE[0]}")/../../xcluster}")"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$(mktemp -d)"
PORT=18793
TTY_PORT=18794
URL="http://127.0.0.1:${PORT}"
trap 'kill "${SERVE:-0}" 2>/dev/null && wait "${SERVE:-0}" 2>/dev/null; rm -rf "${WORK}"' EXIT # TERM: the watcher stops its core
export HOME="${WORK}/home" XDG_DATA_HOME="${WORK}/home/.local/share" XDG_CONFIG_HOME="${WORK}/home/.config"
export XCLUSTER_CONFIG_DIR="${WORK}/cfg" XCLUSTER_DATA_DIR="${WORK}/data" XCLUSTER_SOCKET="${WORK}/sock"
export PATH="${HOME}/.local/bin:${PATH}"
LINKS="${HOME}/.local/bin"
BASH_DONE="${XDG_DATA_HOME}/bash-completion/completions"
ZSH_DONE="${XDG_DATA_HOME}/zsh/site-functions"
command mkdir -p "${WORK}/cfg" "${WORK}/data" "${LINKS}" "${BASH_DONE}"
install -m 755 "${BUILT}" "${LINKS}/xcluster" # installed (~/.local/bin): its desktop entry written too (a build being tried leaves it alone)
BIN="${LINKS}/xcluster"
printf '[commands]\nclaude = "%s/../harness/fake_claude.py"\n[web]\nenabled = true\nport = %s\ntty_port = %s\nhttps = false\n' "${HERE}" "${PORT}" "${TTY_PORT}" \
    > "${WORK}/cfg/config.toml"
fail=0
check() { # <what> <condition: 0 = ok>
    if [[ "$2" == 0 ]]; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}

# ---- the command line: a name, its command and completions ----
"${BIN}" name | grep -q '^name: xcluster (the default)'; check "the default name" "$?"
"${BIN}" name xctest > "${WORK}/out" 2>&1; code=$?
[[ ${code} == 0 && "$(readlink "${LINKS}/xctest")" == "${BIN}" ]]; check "xcluster name xctest: the command xctest -> xcluster" "$?"
grep -q 'written by xcluster name' "${BASH_DONE}/xctest" && grep -q '^complete -F _xcluster xctest$' "${BASH_DONE}/xctest"; check "its bash completion" "$?"
bash -c "source '${BASH_DONE}/xctest' && complete -p xctest" 2> /dev/null | grep -q '_xcluster xctest'; check "the completion loads in bash" "$?"
if command -v zsh > /dev/null; then
    [[ "$(head -1 "${ZSH_DONE}/_xctest")" == '#compdef xctest' ]]; check "its zsh completion (#compdef xctest)" "$?"
fi
grep -q '^name = "xctest"' "${WORK}/cfg/config.toml"; check "config.toml: [ui] name = xctest" "$?"
[[ "$(head -1 "${WORK}/data/name")" == xctest ]]; check "<data>/name keeps the command made" "$?"
grep -q '^Name=xctest$' "${XDG_DATA_HOME}/applications/xcluster.desktop"; check "the desktop entry shows xctest (its file keeps xcluster)" "$?"
"${LINKS}/xctest" --version | grep -q '^xcluster [0-9]'; check "xctest --version: the line of xcluster (read by the updates)" "$?"
"${LINKS}/xctest" name | grep -q '^name: xctest (the command xctest -> '; check "xctest name: the name and its command" "$?"
"${LINKS}/xctest" --help | head -1 | grep -q '^xctest [0-9.]* (xcluster) - '; check "the help: xctest <version> (xcluster)" "$?"
"${BIN}" nosuchcommand 2>&1 | grep -q '^xctest: '; check "an error says xctest" "$?"

# ---- a new name: the previous command and completions removed, a file of someone else kept ----
printf '# my own completion\n' > "${BASH_DONE}/other1"
"${BIN}" name other1 > "${WORK}/out" 2>&1; code=$?
[[ ${code} == 0 && -L "${LINKS}/other1" && ! -e "${LINKS}/xctest" && ! -e "${BASH_DONE}/xctest" ]]; check "renamed: the command and completion of xctest removed" "$?"
grep -q 'removed: the command xctest' "${WORK}/out"; check "the removal said" "$?"
[[ "$(cat "${BASH_DONE}/other1")" == '# my own completion' ]] && grep -q 'exists already (not made by xcluster): kept' "${WORK}/out"
check "a completion file of someone else kept and said" "$?"

# ---- refused: nothing changed ----
printf 'mine\n' > "${LINKS}/mine"
! "${BIN}" name mine > "${WORK}/out" 2>&1 && grep -q 'exists already (not made by xcluster)' "${WORK}/out" && [[ "$(cat "${LINKS}/mine")" == mine ]]
check "a file of someone else in ~/.local/bin: refused, kept" "$?"
! "${BIN}" name ls > "${WORK}/out" 2>&1 && grep -q 'the command ls exists already' "${WORK}/out"; check "a command that exists (ls): refused" "$?"
! "${BIN}" name 'bad name' > /dev/null 2>&1 && ! "${BIN}" name 'a/b' > /dev/null 2>&1; check "odd characters: refused" "$?"
[[ -L "${LINKS}/other1" ]] && grep -q '^name = "other1"' "${WORK}/cfg/config.toml"; check "a refused name changes nothing" "$?"

# ---- the default again ----
"${BIN}" name default > "${WORK}/out" 2>&1; code=$?
[[ ${code} == 0 && ! -e "${LINKS}/other1" && ! -e "${WORK}/data/name" ]] && grep -q '^name = ""' "${WORK}/cfg/config.toml"
check "xcluster name default: the command removed, the name empty" "$?"
grep -q '^Name=xcluster$' "${XDG_DATA_HOME}/applications/xcluster.desktop"; check "the desktop entry shows xcluster again" "$?"
[[ "$(cat "${BASH_DONE}/other1")" == '# my own completion' ]]; check "the completion of someone else still there" "$?"

# ---- the core: a name written in config.toml applied, its web page named ----
"${BIN}" serve --no-global > "${WORK}/serve.log" 2>&1 < /dev/null &
SERVE=$!
for _ in $(seq 1 120); do # its web access open (a loaded computer: more than a few seconds)
    command curl -s -o /dev/null "${URL}/" && break
    sleep 0.25
done
command curl -s "${URL}/" | grep -q '<title>xcluster</title>'; check "the web page: xcluster" "$?"
sed -i 's/^name = ""/name = "fromfile"/' "${WORK}/cfg/config.toml"
for _ in $(seq 1 60); do # read again by the core (its file watched), applied at its next tick
    [[ -L "${LINKS}/fromfile" ]] && break
    sleep 0.25
done
[[ "$(readlink "${LINKS}/fromfile")" == "${BIN}" ]]; check "config.toml edited: the core makes the command fromfile" "$?"
page="$(command curl -s "${URL}/")"
grep -q '<title>fromfile</title>' <<< "${page}" && ! grep -q '@@XC_NAME@@' <<< "${page}"; check "the web page: fromfile (no token left)" "$?"
command curl -s "http://127.0.0.1:${TTY_PORT}/" | grep -q '<title>fromfile · terminal</title>'; check "the terminal page: fromfile" "$?"

exit "${fail}"
