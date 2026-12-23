#!/usr/bin/env bash
# Regression test: /model (and /effort) typed while a session works never drops the running turn nor sends its prompt
# again: the model live (set_model), the effort at the end of the turn; the queued prompt goes once to the new agent.
# Isolated core + a fake `claude` (tests/harness/fake_claude.py).
# Usage: tests/agent/model_change.sh [path/to/xcluster]   (default: <repository>/xcluster)
set -euo pipefail

BIN="${1:-$(dirname "${BASH_SOURCE[0]}")/../../xcluster}"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORK="$(mktemp -d)"
trap 'kill "${SERVE:-0}" 2>/dev/null || true; rm -rf "${WORK}"' EXIT

export XCLUSTER_CONFIG_DIR="${WORK}/cfg" XCLUSTER_DATA_DIR="${WORK}/data" XCLUSTER_SOCKET="${WORK}/sock"
source "$(dirname "${BASH_SOURCE[0]}")/../harness/isolate.sh"   # refuses the real config / data / socket of the user, a home of its own
export FAKE_CLAUDE_LOG="${WORK}/log" FAKE_CLAUDE_DELAY=5
command mkdir -p "${WORK}/cfg" "${WORK}/data" "${WORK}/proj"
printf '[commands]\nclaude = "%s/../harness/fake_claude.py"\n' "${HERE}" > "${WORK}/cfg/config.toml"

"${BIN}" serve --no-global > "${WORK}/serve.log" 2>&1 &
SERVE=$!
sleep 3
ID="$("${BIN}" spawn "${WORK}/proj" --name t1 --rtk)"
: > "${WORK}/log"

"${BIN}" send "${ID}" "slow one" --rtk > /dev/null
sleep 1
"${BIN}" send "${ID}" "second queued" --rtk > /dev/null
"${BIN}" model "${ID}" sonnet --rtk > /dev/null      # /model typed in an interface: the value, then where it applies (this session)
"${BIN}" effort "${ID}" low --rtk > /dev/null
sleep 14

fail=0
check() { # <what> <condition command...>
    local what="$1"
    shift
    if "$@"; then echo "ok   ${what}"; else echo "FAIL ${what}"; fail=1; fi
}
check "the model changed" bash -c "'${BIN}' list --rtk | grep -q 'claude/sonnet'"
check "the model asked live" grep -qF 'SET_MODEL sonnet' "${WORK}/log"
check "the running prompt sent once" test "$(grep -cF 'PROMPT "slow one"' "${WORK}/log")" -eq 1
check "the queued prompt reached the agent once" test "$(grep -cF 'PROMPT "second queued"' "${WORK}/log")" -eq 1
check "--model sonnet --effort low given to the new agent" grep -qF '"--model", "sonnet", "--effort", "low"' "${WORK}/log"
exit "${fail}"
