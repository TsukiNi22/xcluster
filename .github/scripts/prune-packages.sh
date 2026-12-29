#!/usr/bin/env bash
# Prunes the package repository (a gh-pages checkout). Kept: the 5 last stable majors (X.0.0), the 3 last stable minors (X.Y.0),
# the last stable fix (X.Y.Z), the newest stable whatever its kind and the last pre-release; everything else goes, for good.
# The sub-packages of a version require that same version, so a version is kept or removed whole.
# Usage: prune-packages.sh <directory> [none|pre|all] [format folder...]
#   the folders where files may be removed (default: fedora debian/pool arch); the versions kept are counted over all of them
#   none (default): nothing removed, the versions that would go listed; pre: the pre-releases removed, the stable ones listed;
#   all: both channels removed
set -euo pipefail

root="${1:?the directory of the gh-pages checkout}"
apply="${2:-none}"
shift $(($# > 1 ? 2 : 1))
formats=("${@:-}")
[ -n "${formats[0]}" ] || formats=(fedora debian/pool arch)
case "$apply" in
    none|pre|all) ;;
    *) echo "prune-packages: none, pre or all, not '$apply'" >&2; exit 2 ;;
esac

# The packages of a channel (stable | pre), as "<version> <path>" lines
packages() {
    local channel="$1" dir
    for dir in "$root"/fedora "$root"/debian/pool "$root"/arch; do
        [ -d "$dir" ] || continue
        find "$dir" -type f \( -name '*.rpm' -o -name '*.deb' -o -name '*.pkg.tar.zst' \) -print
    done | awk -v channel="$channel" '{
        name = $0; sub(/.*\//, "", name)
        if ((name ~ /-pre-[0-9]/) != (channel == "pre")) next
        if (match(name, /-[0-9]+\.[0-9]+\.[0-9]+-/)) print substr(name, RSTART + 1, RLENGTH - 2), $0
    }'
}

for channel in stable pre; do
    versions=$(packages "$channel" | awk '{print $1}' | sort -uV)
    [ -n "$versions" ] || continue
    if [ "$channel" = stable ]; then
        kept=$({
            awk '/\.0\.0$/' <<< "$versions" | tail -n 5
            awk '/\.0$/ && !/\.0\.0$/' <<< "$versions" | tail -n 3
            awk '!/\.0$/' <<< "$versions" | tail -n 1
            tail -n 1 <<< "$versions"
        } | sort -uV)
    else
        kept=$(tail -n 1 <<< "$versions")
    fi
    gone=$(awk 'NR == FNR {keep[$0] = 1; next} !($0 in keep)' <(echo "$kept") <(echo "$versions"))
    echo "$channel kept: $(tr '\n' ' ' <<< "$kept")"
    echo "$channel removed: $(tr '\n' ' ' <<< "$gone")"
    [ -n "$gone" ] || continue
    removing=no
    if [ "$apply" = all ] || [ "$apply" = "$channel" ]; then removing=yes; fi
    count=0
    while read -r version path; do
        grep -qxF "$version" <<< "$gone" || continue
        listed=no
        for format in "${formats[@]}"; do
            [[ "$path" == "$root/$format/"* ]] && listed=yes
        done
        [ "$listed" = yes ] || continue
        count=$((count + 1))
        [ "$removing" = yes ] && rm -f -- "$path" "$path.sig"
    done < <(packages "$channel")
    if [ "$removing" = yes ]; then echo "$channel: $count files removed"; else echo "$channel: $count files would be removed (nothing done)"; fi
done
