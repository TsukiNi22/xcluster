#!/usr/bin/env bash
# Regression test: the documentation online - /docs of the web access sent to the gh-pages of xcluster without a login (the query kept,
# nothing else of the server reachable through it), the map of the screens served here (the ? of the page), the page framed from the site
# only (CSP frame-src), the search on the index of the site (kept a day in <data>/docs: c2dmp-hsm, a typo found, both languages), the command
# `xcluster docs` and the MCP tool `docs`. Isolated core (own config / data / socket / port), no network needed (the index seeded).
# Usage: tests/app/docs.sh [path/to/xcluster]   (default: <repository>/xcluster)
# shellcheck disable=SC2319 # the $? given to check is the result of the condition before it, on purpose
set -uo pipefail   # xstyle: ignore-file SH-STRICT (no -e: a failed check is reported, the others still run)
BIN="${1:-$(dirname "${BASH_SOURCE[0]}")/../../xcluster}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$(mktemp -d)"
PORT=18792
URL="http://127.0.0.1:${PORT}"
SITE="https://tsukini22.github.io/xcluster/docs/"
trap 'kill "${SERVE:-0}" 2>/dev/null && wait "${SERVE:-0}" 2>/dev/null; rm -rf "${WORK}"' EXIT # TERM: the watcher stops its core (SIGKILL would leave it)
export XCLUSTER_CONFIG_DIR="${WORK}/cfg" XCLUSTER_DATA_DIR="${WORK}/data" XCLUSTER_SOCKET="${WORK}/sock"
command mkdir -p "${WORK}/cfg" "${WORK}/data/docs"
fail=0
check() { # <what> <condition: 0 = ok>
    if [[ "$2" == 0 ]]; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}
# the index of the site, as if read today (fresh: no network)
cat > "${WORK}/data/docs/search-index.json" << 'EOF'
{"version": "2.0.0", "commit": "test", "entries": [
 {"k": "docs", "l": "en", "t": "Fork a session", "d": "A copy of a conversation", "u": "sessions.html#fork", "x": "fork copy branch"},
 {"k": "docs", "l": "fr", "t": "Sous-sessions", "d": "Les sessions de la session globale", "u": "sub-sessions.html", "x": "sous session"},
 {"k": "tools", "l": "en", "t": "session_send", "d": "Send a prompt to a session", "u": "callbacks-mcp.html#session_send", "x": ""},
 {"k": "settings", "l": "en", "t": "heavy_run", "d": "Run a heavy command through the orchestrator", "u": "orchestrator.html#heavy_run", "x": "orchestrator"},
 {"k": "docs", "l": "fr", "t": "Orchestrateur", "d": "Les commandes lourdes passent par l'orchestrateur", "u": "orchestrator.html", "x": "orchestrator heavy_run"}
]}
EOF
printf '[commands]\nclaude = "%s/../harness/fake_claude.py"\n[web]\nenabled = true\nport = %s\nhttps = false\n' "${HERE}" "${PORT}" > "${WORK}/cfg/config.toml"
"${BIN}" serve --no-global > "${WORK}/serve.log" 2>&1 < /dev/null &
SERVE=$!
for _ in $(seq 1 120); do # its web access open (a loaded computer: more than a few seconds)
    command curl -s -o /dev/null "${URL}/docs/docs-map.json" && break
    sleep 0.25
done

command curl -s -D "${WORK}/head" -o /dev/null "${URL}/docs/"
grep -qi '^HTTP/1.1 302' "${WORK}/head"; check "/docs/ answers without a login: sent online" "$?"
grep -qi "^Location: ${SITE}"$'\r'"\?$" "${WORK}/head"; check "/docs/: the home page of the site" "$?"
command curl -s -D "${WORK}/head2" -o /dev/null "${URL}/docs/settings.html?embed=1&lang=fr&theme=dark&q=a%20b&token=x"
grep -qi "^Location: ${SITE}settings.html?embed=1&lang=fr&q=a%20b&theme=dark" "${WORK}/head2"; check "a page: its query kept (embed, lang, q, theme only)" "$?"
command curl -s -D "${WORK}/head5" -o /dev/null "${URL}/docs/a%0d%0aSet-Cookie:%20x=1"
! grep -qi '^Set-Cookie' "${WORK}/head5" && grep -qi "^Location: ${SITE}"$'\r'"\?$" "${WORK}/head5"; check "an odd page name: the home page, no header added" "$?"
[[ "$(command curl -s -o /dev/null -w '%{http_code}' "${URL}/docs")" == 302 ]]; check "/docs goes online too" "$?"
[[ "$(command curl -s -o /dev/null -w '%{http_code}' --path-as-is "${URL}/docs/../api/state")" != 200 ]]; check "no path out of /docs" "$?"
command curl -s -D "${WORK}/head6" -o /dev/null --path-as-is "${URL}/docs/a/../../etc/passwd"
grep -qi "^Location: ${SITE}"$'\r'"\?$" "${WORK}/head6"; check "a page with ..: the home page of the site" "$?"
command curl -s -D "${WORK}/head3" -o "${WORK}/map.json" "${URL}/docs/docs-map.json"
grep -qi '^HTTP/1.1 200' "${WORK}/head3" && python3 -c "import json,sys; assert isinstance(json.load(open(sys.argv[1])), dict)" "${WORK}/map.json"
check "the map of the screens served here (JSON)" "$?"
command curl -s -D "${WORK}/head4" -o /dev/null "${URL}/"
grep -qi "^Content-Security-Policy:.*frame-src 'self' https://tsukini22.github.io;" "${WORK}/head4"; check "the page frames the site online only" "$?"
en="$(command curl -s "${URL}/docs/search?q=forq&lang=en")"
grep -q 'Fork a session' <<< "${en}" && grep -q "${SITE}sessions.html#fork" <<< "${en}"; check "search: a typo (forq) finds fork, its page online" "$?"
fr="$(command curl -s "${URL}/docs/search?q=sous-sesion&lang=fr")"
grep -q 'Sous-sessions' <<< "${fr}"; check "search: French, a typo (sous-sesion)" "$?"
tool="$(command curl -s "${URL}/docs/search?q=session_send&lang=en")"
grep -q '"k":"tools"' <<< "${tool}"; check "search covers the MCP tools" "$?"
none="$(command curl -s "${URL}/docs/search?q=zzzzqqqq&lang=en")"
grep -q '"results":\[\]' <<< "${none}" && grep -q "?q=zzzzqqqq&lang=en" <<< "${none}"; check "search: nothing found, an empty list and the search online" "$?"
out="$("${BIN}" docs search orchestrator < /dev/null)"
grep -q "${SITE}orchestrator.html" <<< "${out}"; check "xcluster docs search (the language of the computer)" "$?"
link="$("${BIN}" docs url < /dev/null)"
[[ "${link}" == "${SITE}" ]]; check "xcluster docs url: the site online" "$?"
noshow="$(env -u DISPLAY -u WAYLAND_DISPLAY "${BIN}" docs open < /dev/null)"
grep -q "no display.*${SITE}" <<< "${noshow}"; check "xcluster docs open without a display: its address told" "$?"
mcp() {
    {
        printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"t","version":"1"}}}' \
            '{"jsonrpc":"2.0","method":"notifications/initialized"}' \
            '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"docs","arguments":{"action":"search","query":"heavy_run"}}}' \
            '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"docs","arguments":{"action":"page","page":"settings"}}}'
        sleep 2
    } | "${BIN}" mcp 2> /dev/null
}
answer="$(mcp)"
grep -q 'heavy_run' <<< "${answer}"; check "MCP tool docs: search" "$?"
grep -q 'settings.html' <<< "${answer}"; check "MCP tool docs: the page of a screen" "$?"

kill "${SERVE}" 2> /dev/null || true
exit "${fail}"
