#!/usr/bin/env bash
# The phone app on an emulator: installed, started without a crash, its connect screen drawn (upright, on its side, a big font,
# an address that answers nothing), screenshots kept.
# Usage: android/emulator-check.sh <apk> <screenshots folder>   (ANDROID_HOME, /dev/kvm; the CI gate runs it)
set -euo pipefail

apk="${1:?apk}"
shots="${2:?screenshots folder}"
sdk="${ANDROID_HOME:?the Android SDK}"
image="system-images;android-34;google_apis;x86_64"
tools="$sdk/cmdline-tools/latest/bin"
adb="$sdk/platform-tools/adb"
app="com.xcluster.app"
command mkdir -p "$shots"
# one folder for avdmanager and for the emulator: their own defaults differ on some systems (XDG_CONFIG_HOME)
export ANDROID_AVD_HOME="${ANDROID_AVD_HOME:-$HOME/.android/avd}"
command mkdir -p "$ANDROID_AVD_HOME"

yes | "$tools/sdkmanager" --install "$image" emulator platform-tools > /dev/null || true
echo no | "$tools/avdmanager" create avd --force -n check -k "$image" -d pixel_5 > /dev/null
"$sdk/emulator/emulator" -avd check -no-window -gpu swiftshader_indirect -no-audio -no-boot-anim -no-snapshot > "$shots/emulator.log" 2>&1 &
emulator=$!
trap '"$adb" emu kill > /dev/null 2>&1 || kill "$emulator" 2> /dev/null || true' EXIT
for _ in $(seq 60); do # an emulator which ended is told at once, not waited for
    kill -0 "$emulator" 2> /dev/null || { tail -n 20 "$shots/emulator.log" >&2; exit 1; }
    timeout 5 "$adb" wait-for-device && break
done
booted=""
for _ in $(seq 150); do
    booted="$("$adb" shell getprop sys.boot_completed 2> /dev/null | tr -d '\r' || true)"
    [[ "$booted" == 1 ]] && break
    sleep 2
done
[[ "$booted" == 1 ]] || { echo "the emulator did not boot" >&2; exit 1; }

# the screen as it is now; the app must still run
shot() {
    sleep "${2:-4}"
    "$adb" exec-out screencap -p > "$shots/$1.png"
    "$adb" shell pidof "$app" > /dev/null || {
        echo "$1: the app no longer runs" >&2
        "$adb" logcat -d -b crash >&2
        # why it ended (killed, finished, left): what Android wrote of it
        "$adb" logcat -d -b main,system,events | grep -E "$app|lowmemorykiller" | tail -n 40 >&2
        exit 1
    }
    echo "ok   $1"
}

# the middle of the first view showing this text (or of this class): "x y"
middle() {
    "$adb" shell rm -f /sdcard/ui.xml # a dump which fails must not leave the screen of before
    for _ in 1 2 3; do
        "$adb" shell uiautomator dump /sdcard/ui.xml > /dev/null 2>&1 || true
        "$adb" shell test -s /sdcard/ui.xml && break
        sleep 3
    done
    "$adb" exec-out cat /sdcard/ui.xml | python3 -I -c '
import re, sys
key, value = sys.argv[1], sys.argv[2]
for node in re.findall(r"<node [^>]*>", sys.stdin.read()):
    if f"{key}=\"{value}\"" in node:
        x1, y1, x2, y2 = map(int, re.search(r"bounds=\"\[(\d+),(\d+)\]\[(\d+),(\d+)\]\"", node).groups())
        print((x1 + x2) // 2, (y1 + y2) // 2)
        break
else:
    sys.exit(f"no view with {key} {value}")
' "$1" "$2"
}

"$adb" install -r "$apk" > /dev/null
"$adb" shell pm grant "$app" android.permission.POST_NOTIFICATIONS || true
"$adb" logcat -c
"$adb" shell am start -W -n "$app/.MainActivity" > /dev/null
shot connect 8

"$adb" shell settings put system accelerometer_rotation 0
"$adb" shell settings put system user_rotation 1
shot connect-sideways
"$adb" shell settings put system user_rotation 0

"$adb" shell settings put system font_scale 1.6
shot connect-big-font 6
"$adb" shell settings put system font_scale 1.0
sleep 4

# an address nothing answers: the app says so, and stays
where="$(middle class android.widget.EditText)" # assigned first: a view not found ends the check
read -r x y <<< "$where"
"$adb" shell input tap "$x" "$y"
sleep 3
"$adb" shell input keyevent 123
"$adb" shell input text "127.0.0.1:9"
sleep 2
# back hides the keyboard; without one on the screen it would leave the app
if "$adb" shell dumpsys input_method | grep -q "mInputShown=true"; then
    "$adb" shell input keyevent 4
    sleep 2
fi
where="$(middle text Connect 2> /dev/null || middle text CONNECT)"
read -r x y <<< "$where"
"$adb" shell input tap "$x" "$y"
shot nothing-answers 15

crashes="$("$adb" logcat -d -b crash)"
if [[ "$crashes" == *"$app"* ]]; then
    printf 'the app crashed:\n%s\n' "$crashes" >&2
    exit 1
fi
echo "ok   no crash"
