#!/usr/bin/env bash
# xcluster for Android: its APK built with the Android SDK alone (aapt2, javac, d8, apksigner; no Gradle).
# Usage: android/build.sh <version> <xcluster binary> [out dir] [label]   (default: ~/.local/share/xcluster/app, xcluster)
# Run by `xcluster app build` (the label: the name of xcluster on this computer, `xcluster name`).
# The signing key is made once (~/.config/xcluster/android/release.jks): the updates of the app need the same one.
set -euo pipefail

version="${1:?version}"
binary="${2:?xcluster binary (its icon)}"
out="${3:-${XDG_DATA_HOME:-$HOME/.local/share}/xcluster/app}"
label="${4:-xcluster}"
here="$(cd "$(dirname "$0")" && pwd)"
sdk="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}"

# the newest platform and build tools installed
platform="$(ls -d "$sdk"/platforms/android-* 2> /dev/null | sort -V | tail -1 || true)"
tools="$(ls -d "$sdk"/build-tools/* 2> /dev/null | sort -V | tail -1 || true)"
if [[ -z "$platform" || -z "$tools" || ! -x "$tools/aapt2" ]] || ! command -v javac > /dev/null || ! command -v keytool > /dev/null; then
    echo "the Android app needs the Android SDK (platforms, build-tools) and a JDK (ANDROID_HOME)" >&2
    exit 1
fi
android="$platform/android.jar"
IFS=. read -r major minor patch <<< "$version"
# its Android versionCode, always growing: up to 999 patches a minor and 999 minors a major (1.4.123 < 1.5.0)
code=$(( major * 1000000 + minor * 1000 + ${patch:-0} ))

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
command mkdir -p "$work/res/mipmap-mdpi" "$work/res/mipmap-hdpi" "$work/res/mipmap-xhdpi" "$work/res/mipmap-xxhdpi" "$work/res/mipmap-xxxhdpi" \
    "$work/gen/com/xcluster/app" "$work/classes" "$out"

# its icon: ^_^ of xcluster on a dark rounded square
"$binary" icon happy > "$work/icon.svg" < /dev/null
for pair in mdpi:48 hdpi:72 xhdpi:96 xxhdpi:144 xxxhdpi:192; do
    density="${pair%%:*}"
    size="${pair##*:}"
    if command -v magick > /dev/null; then
        magick -background none "$work/icon.svg" -resize "$((size * 82 / 100))x$((size * 82 / 100))" -gravity center \
            \( -size "${size}x${size}" xc:none -fill '#1e2128' -draw "roundrectangle 0,0,$((size - 1)),$((size - 1)),$((size / 5)),$((size / 5))" \) \
            +swap -composite "$work/res/mipmap-$density/ic_launcher.png"
    elif command -v rsvg-convert > /dev/null; then
        rsvg-convert -w "$size" -h "$size" "$work/icon.svg" -o "$work/res/mipmap-$density/ic_launcher.png"
    else
        echo "skip the Android app: magick or rsvg-convert is needed for its icon"
        exit 0
    fi
done

# the notifications: the status bar icon is a flat alpha mask (white on transparent: the terminals and its face cut out of the front one,
# 24 dp at every density) and the large icon the coloured logo (the launcher one, 256 px)
sed -e 's/#8a93a6/#ffffff/g; s/#6d8ef0/#ffffff/g; s/#15171b/#000000/g; s/ opacity="[.0-9]*"//g' "$work/icon.svg" > "$work/stat.svg"
if command -v magick > /dev/null; then
    for pair in mdpi:24 hdpi:36 xhdpi:48 xxhdpi:72 xxxhdpi:96; do
        density="${pair%%:*}"
        size="${pair##*:}"
        command mkdir -p "$work/res/drawable-$density"
        magick -background none -density 384 "$work/stat.svg" -resize "${size}x${size}" -gravity center -extent "${size}x${size}" "$work/stat.png"
        # alpha = its alpha x its brightness (the black face: a hole), the colour white
        magick "$work/stat.png" \( +clone -alpha extract \) \( -clone 0 -alpha off -colorspace Gray \) -delete 0 -compose Multiply -composite "$work/stat-mask.png"
        magick -size "${size}x${size}" xc:white "$work/stat-mask.png" -alpha off -compose CopyOpacity -composite "$work/res/drawable-$density/ic_stat.png"
    done
    command mkdir -p "$work/res/drawable-nodpi"
    magick -background none -density 768 "$work/icon.svg" -resize 210x210 -gravity center \
        \( -size 256x256 xc:none -fill '#1e2128' -draw "roundrectangle 0,0,255,255,52,52" \) +swap -composite "$work/res/drawable-nodpi/ic_large.png"
else
    # rsvg-convert alone: the same files (the code names them), the face not cut out nor the square behind the large one
    for pair in mdpi:24 hdpi:36 xhdpi:48 xxhdpi:72 xxxhdpi:96; do
        density="${pair%%:*}"
        size="${pair##*:}"
        command mkdir -p "$work/res/drawable-$density"
        rsvg-convert -w "$size" -h "$size" "$work/stat.svg" -o "$work/res/drawable-$density/ic_stat.png"
    done
    command mkdir -p "$work/res/drawable-nodpi"
    rsvg-convert -w 256 -h 256 "$work/icon.svg" -o "$work/res/drawable-nodpi/ic_large.png"
fi

# its name under the icon: the label given (XML escaped) in a copy of the manifest
shopt -u patsub_replacement 2> /dev/null || true
escaped="${label//&/&amp;}"
escaped="${escaped//</&lt;}"
escaped="${escaped//>/&gt;}"
escaped="${escaped//\"/&quot;}"
manifest="$(< "$here/AndroidManifest.xml")"
printf '%s\n' "${manifest//android:label=\"xcluster\"/android:label=\"$escaped\"}" > "$work/AndroidManifest.xml"
# and in its texts (BuildConfig.NAME): Java escaped
jname="${label//\\/\\\\}"
jname="${jname//\"/\\\"}"

# resources, then the code (its version as BuildConfig), then the dex, then signed
"$tools/aapt2" compile --dir "$work/res" -o "$work/res.zip"
"$tools/aapt2" link -I "$android" --manifest "$work/AndroidManifest.xml" -o "$work/base.apk" --java "$work/gen" \
    --min-sdk-version 29 --target-sdk-version 35 --version-code "$code" --version-name "$version" "$work/res.zip"
printf 'package com.xcluster.app;\npublic final class BuildConfig {\n    public static final String VERSION = "%s";\n    public static final int CODE = %d;\n    public static final String BUILT = "%s";\n    public static final String NAME = "%s";\n}\n' "$version" "$code" "$(date +%Y-%m-%d\ %H:%M)" "$jname" \
    > "$work/gen/com/xcluster/app/BuildConfig.java"
mapfile -t sources < <(find "$here/src" "$work/gen" -name '*.java')
javac --release 17 -nowarn -classpath "$android" -d "$work/classes" "${sources[@]}" 2> "$work/javac.log" \
    || { cat "$work/javac.log"; exit 1; }
mapfile -t classes < <(find "$work/classes" -name '*.class')
"$tools/d8" --release --min-api 29 --lib "$android" --output "$work" "${classes[@]}"
(cd "$work" && zip -q -j base.apk classes.dex)
"$tools/zipalign" -f -p 4 "$work/base.apk" "$work/aligned.apk"
key="${XDG_CONFIG_HOME:-$HOME/.config}/xcluster/android/release.jks"
if [[ ! -f "$key" ]]; then
    command mkdir -p "$(dirname "$key")"
    keytool -genkeypair -keystore "$key" -alias xcluster -keyalg EC -groupname secp256r1 -validity 10000 \
        -storepass xcluster -keypass xcluster -dname "CN=xcluster" > /dev/null 2>&1
    chmod 600 "$key"
fi
# its password: xcluster, or claude-cluster for a key made before the rename (claude-cluster 1.x) - the same key kept: the phones update
pass=xcluster
if ! keytool -list -keystore "$key" -storepass "$pass" > /dev/null 2>&1; then
    pass=claude-cluster
    if ! keytool -list -keystore "$key" -storepass "$pass" > /dev/null 2>&1; then
        echo "the signing key $key does not open: move it away to make a new one (the phones then remove the app and install it again)" >&2
        exit 1
    fi
fi
"$tools/apksigner" sign --ks "$key" --ks-pass "pass:$pass" --key-pass "pass:$pass" --out "$out/xcluster.apk" "$work/aligned.apk"
rm -f "$out/xcluster.apk.idsig"
echo "$version" > "$out/version.txt"
echo "android app $version built -> $out/xcluster.apk"
