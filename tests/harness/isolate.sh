#!/usr/bin/env bash
# Sourced by every test right after its XCLUSTER_* exports (WORK = its temporary folder): refuses the real files of the
# user (config, data, socket) and gives the test a home of its own, so that nothing a core under test resolves from HOME
# (the default prompts, ~/.claude.json, the tools' caches...) can reach the real ones.
# xstyle: ignore-file SH-STRICT (sourced: a strict mode here would change the one of every test)
REAL_HOME="$(getent passwd "$(id -u)" | cut -d: -f6)"
for var in XCLUSTER_CONFIG_DIR XCLUSTER_DATA_DIR XCLUSTER_SOCKET; do
    value="${!var:-}"
    case "${value}" in
        "" | "${REAL_HOME}/.config/xcluster"* | "${REAL_HOME}/.local/share/xcluster"* | "${XDG_RUNTIME_DIR:-/nonexistent}/xcluster"*)
            echo "isolate: ${var}='${value}' is not isolated (the real files of the user): refused" >&2
            exit 2
            ;;
    esac
done
if [[ -z "${WORK:-}" || "${WORK}" == "${REAL_HOME}" || "${WORK}" == "/" ]]; then
    echo "isolate: WORK='${WORK:-}' is not a temporary folder: refused" >&2
    exit 2
fi
command mkdir -p "${WORK}/home"
export HOME="${WORK}/home"
unset XDG_CONFIG_HOME XDG_DATA_HOME
