#!/usr/bin/env bash
# The shims of <runtime>/heavy (make, cmake... -> xcluster-run), the run logs of xcluster-run and its poll hook,
# all without a core: the real command runs as it is, a failed command names its full log, a poll gets one hint.
# usage: heavy_shims.sh <xcluster-run binary>
# shellcheck disable=SC2319 # the $? given to check is the result of the condition before it, on purpose
set -u   # xstyle: ignore-file SH-STRICT (no -e: a failed check is reported, the others still run)
RUN="$(realpath "${1:-build/xcluster-run}")"
WORK="$(mktemp -d)"
trap 'command rm -rf "${WORK}"' EXIT
export HOME="${WORK}/home"
export XDG_DATA_HOME="${WORK}/data"
export XDG_RUNTIME_DIR="${WORK}/runtime"
export XCLUSTER_SOCKET="${WORK}/runtime/xcluster/control.sock" # no core behind it
unset CLUSTER_RUN_JOB CLUSTER_RUN_OFF CLUSTER_RUN_SESSION CLUSTER_RUN_SOCKET XCLUSTER_DATA_DIR
command mkdir -p "${HOME}" "${WORK}/real" "${WORK}/heavy" "${WORK}/runtime/xcluster"
fail=0
check() { # <what> <condition: 0 = ok>
    if [[ "$2" == 0 ]]; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi
}

# ---- the shims: the real command of that name, its arguments as they are ----
printf '#!/usr/bin/env bash\necho "real make: $*"\n[[ "${CLUSTER_RUN_JOB:-}" == 1 ]] && echo in-job\nexit 7\n' > "${WORK}/real/make"
chmod +x "${WORK}/real/make"
ln -s "${RUN}" "${WORK}/heavy/make"
ln -s "${RUN}" "${WORK}/heavy/xc-no-such-tool" # no real command of that name
SHIM_PATH="${WORK}/heavy:${WORK}/real:/usr/bin:/bin"
out="$(PATH="${SHIM_PATH}" make -j2 all 2>&1)"; code=$?
[[ "${out}" == "real make: -j2 all" && ${code} == 7 ]]; check "no core: the shim runs the real make, its exit code kept" "$?"
out="$(PATH="${SHIM_PATH}" CLUSTER_RUN_OFF=1 make x 2>&1)"; code=$?
[[ "${out}" == "real make: x" && ${code} == 7 ]]; check "CLUSTER_RUN_OFF=1: the real make at once" "$?"
out="$(PATH="${SHIM_PATH}" CLUSTER_RUN_JOB=1 make y 2>&1)"
[[ "${out}" == $'real make: y\nin-job' ]]; check "inside a job (CLUSTER_RUN_JOB=1): the real make at once" "$?"
out="$(PATH="${SHIM_PATH}" xc-no-such-tool 2>&1)"; code=$?
[[ ${code} == 127 && "${out}" == *"xc-no-such-tool: command not found"* ]]; check "no real command: 127, not the shim itself" "$?"

# ---- the run logs: a failed command names its full output, a good one leaves nothing ----
CLUSTER_RUN_OFF=1 "${RUN}" --quiet -- bash -c 'echo out-line; echo err-line >&2; exit 3' > "${WORK}/out" 2> "${WORK}/err"; code=$?
log="$(command sed -n 's/^\[full output: \(.*\)\]$/\1/p' "${WORK}/err")"
[[ ${code} == 3 && -n "${log}" && -f "${log}" ]]; check "a failed command: [full output: <log>] on stderr" "$?"
[[ "${log}" == "${XDG_DATA_HOME}/xcluster/run-logs/"*"-bash-"*".log" ]]; check "the log in <data>/run-logs, named by the command" "$?"
grep -q '^out-line$' "${log}" && grep -q '^err-line$' "${log}" && [[ "$(stat -c %a "${log}")" == 600 ]]; check "the log holds both streams, mode 600" "$?"
grep -q '^out-line$' "${WORK}/out"; check "the output still reaches the caller" "$?"
CLUSTER_RUN_OFF=1 "${RUN}" --quiet -- bash -c 'echo fine' > /dev/null 2> "${WORK}/err"; code=$?
[[ ${code} == 0 && "$(command ls "${XDG_DATA_HOME}/xcluster/run-logs" | wc -l)" == 1 ]] && ! grep -q 'full output' "${WORK}/err"; check "a good command: its log removed, no marker" "$?"

# ---- the poll hook: one hint for a long sleep, then quiet for 10 minutes ----
hook() { "${RUN}" --hook post; }
call() { printf '{"tool_name":"Bash","session_id":"%s","tool_input":{"command":%s%s}}' "$1" "$2" "${3:-}"; }
out="$(call s1 '"sleep 60; cat x"' | hook)"
[[ "${out}" == *'"hookEventName":"PostToolUse"'* && "${out}" == *run_in_background* ]]; check "sleep 60: the hint" "$?"
[[ -z "$(call s1 '"sleep 90"' | hook)" ]]; check "the same session again: quiet (10 min)" "$?"
[[ -n "$(call s2 '"until curl -s x; do sleep 5; done"' | hook)" ]]; check "an until ... do sleep loop, another session: the hint" "$?"
[[ -z "$(call s3 '"sleep 5 && make"' | hook)" ]]; check "a short sleep: quiet" "$?"
[[ -z "$(call s4 '"sleep 2m"' ',"run_in_background":true' | hook)" ]]; check "run_in_background: quiet" "$?"
[[ -n "$(call s5 '"sleep 2m"' | hook)" ]]; check "sleep 2m (minutes): the hint" "$?"
[[ -z "$(printf '{"tool_name":"Read","session_id":"s6","tool_input":{"command":"sleep 60"}}' | hook)" ]]; check "another tool: quiet" "$?"
[[ -z "$(printf 'not json' | hook)" ]]; check "bad input: quiet" "$?"
[[ -f "${WORK}/runtime/xcluster/hooks/poll-s1" ]]; check "the stamp next to the socket" "$?"

exit "${fail}"
