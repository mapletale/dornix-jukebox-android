#!/bin/bash
# Drives the real program on a running emulator: drive.sh APK MUSIC RESULTS
# Every check prints a line. The pictures and the logs stay in RESULTS.
apk="$1" music="$2" out="$3" app=com.dornix.jukebox home=/data/data/com.dornix.jukebox/files
mkdir -p "$out"
bad=0
check() { # name, command
  if eval "$2"; then echo "ok    $1"; else echo "WRONG $1"; bad=$((bad + 1)); fi | tee -a "$out/result.txt"
  grep -q "^WRONG $1$" "$out/result.txt" && bad=1
}
wait_for() { # seconds, command
  for _ in $(seq "$1"); do eval "$2" && return 0; sleep 1; done
  return 1
}
picture() { adb exec-out screencap -p > "$out/$1.png"; }
log() { adb shell cat $home/jukebox.log 2> /dev/null; }
# The first active session of ours: "state=PlaybackState {state=3, position=..." (names since Android 14)
state() { adb shell dumpsys media_session | grep -A30 "DornixJukebox" | grep -m1 -o 'state=[A-Z]*(*[0-9])*, position=[0-9]*'; }
playing() { state | grep -qE 'state=(3|PLAYING)'; }
paused() { state | grep -qE 'state=(2|PAUSED)'; }
session() { adb shell cat $home/session.json 2> /dev/null; }
position() { session | sed -n 's/.*"pos":\([0-9.]*\).*/\1/p'; }
track() { session | sed -n 's/.*"track":\([0-9]*\).*/\1/p'; }
alive() { adb shell pidof $app > /dev/null; }
tap() { adb shell input tap "$1" "$2"; }
top() { adb shell dumpsys activity activities | grep -E "mResumedActivity|topResumedActivity" | head -1; }
touch_text() { # a button of the system, by what is written on it
  adb shell uiautomator dump /sdcard/ui.xml > /dev/null 2>&1
  local at
  at=$(adb shell cat /sdcard/ui.xml | tr '>' '\n' | grep -iE "text=\"($1)\"" | head -1 | sed -n 's/.*bounds="\[\([0-9]*\),\([0-9]*\)\]\[\([0-9]*\),\([0-9]*\)\]".*/\1 \2 \3 \4/p')
  [ -n "$at" ] || return 1
  set -- $at
  tap $((($1 + $3) / 2)) $((($2 + $4) / 2))
}
wide() { # the window of the jukebox is wider than tall, however the tablet is held
  adb shell dumpsys window windows | grep -A40 "Window{.*$app/.*JukeboxActivity" | grep -m1 -oE 'rame=\[[0-9]+,[0-9]+\]\[[0-9]+,[0-9]+\]' |
    tr -c '0-9\n' ' ' | awk '{ ok = $3 - $1 > $4 - $2 } END { exit !ok }'
}
turn() { # how the tablet is held: 0 as it was made, 1 a quarter further
  adb shell settings put system user_rotation "$1"
  [ "$api" -ge 30 ] && adb shell cmd window user-rotation lock "$1"
}

trap 'adb logcat -d > "$out/logcat.txt"; log > "$out/jukebox.log"' EXIT
adb root; adb wait-for-device; sleep 3
# A freshly made tablet is busy with itself, and "the home screen isn't responding" would cover ours.
adb shell settings put global hide_error_dialogs 1
wait_for 120 '[ "$(adb shell cat /proc/loadavg | cut -d. -f1)" -lt 4 ]'
adb shell am broadcast -a android.intent.action.CLOSE_SYSTEM_DIALOGS > /dev/null
adb shell input keyevent KEYCODE_HOME
adb logcat -c
api=$(adb shell getprop ro.build.version.sdk | tr -d '\r')
adb install -g "$apk" || exit 1
adb shell mkdir -p /sdcard/Music
adb push "$music" /sdcard/Music/Jukebox > /dev/null
adb shell settings put system accelerometer_rotation 0
adb shell settings put system user_rotation 0
adb shell settings put secure immersive_mode_confirmations confirmed
adb shell input keyevent KEYCODE_WAKEUP; adb shell wm dismiss-keyguard

# The first start asks for a folder.
adb shell am start -W -n $app/.JukeboxActivity
check "the first picture" 'wait_for 60 "log | grep -q \"the first picture\""'
size=$(adb shell wm size | tail -1 | grep -o '[0-9]*x[0-9]*'); W=${size%x*} H=${size#*x}
[ "$W" -gt "$H" ] || { W=${size#*x} H=${size%x*}; }
check "the window lies on its side" 'wait_for 10 wide'
sleep 4; picture 01-first
language() { adb shell cat $home/settings.json 2> /dev/null | grep -q "\"language\": \"$1\""; }
tap $((W * 657 / 1000)) $((H * 487 / 1000)) # Language
check "another language" 'wait_for 10 "language ru"'
sleep 3; picture 01-language
tap $((W * 657 / 1000)) $((H * 487 / 1000))
check "and English again" 'wait_for 10 "language en"'
sleep 3
tap $((W * 657 / 1000)) $((H * 314 / 1000)) # Choose folder
if [ "$api" -ge 30 ]; then
  check "asks for the files" 'wait_for 15 "top | grep -q settings"'
  sleep 2; picture 01a-permission
  adb shell appops set $app MANAGE_EXTERNAL_STORAGE allow
  adb shell input keyevent KEYCODE_BACK
fi
check "the window with folders" 'wait_for 20 "top | grep -q documentsui"'
sleep 3; picture 01b-folders
check "a folder is chosen" 'wait_for 10 "touch_text \"use this folder|select\""'
sleep 2; touch_text allow # since Android 10
check "and the jukebox knows its path" 'wait_for 15 "adb shell cat $home/settings.json | grep -q /storage/emulated/0/Music"'
sleep 6; picture 01c-chosen
adb shell am force-stop $app

# A folder is chosen by hand in the window of the system, here it is written down.
echo '{"root":"/storage/emulated/0/Music/Jukebox","sounds":true,"volume":1,"endless":true}' > settings.json
adb push settings.json $home/settings.json > /dev/null
adb shell "chown \$(stat -c %u:%g $home) $home/settings.json; chmod 600 $home/settings.json; restorecon $home/settings.json"
adb shell am start -W -n $app/.JukeboxActivity
check "the catalogue is written" 'wait_for 90 "adb shell ls $home/library.cbor > /dev/null 2>&1"'
check "a cover is ready" 'wait_for 40 "adb shell ls $home/covers | grep -q jpg"'
sleep 5; picture 02-shelf
check "two librarians" '[ "$(adb shell ps -A -o NAME | grep -cE "$app:(catalogue|covers)")" = 2 ]'

adb shell input swipe $((W * 7 / 10)) $((H * 4 / 10)) $((W * 3 / 10)) $((H * 4 / 10)) 200
sleep 2; picture 03-swiped
adb shell input swipe $((W * 3 / 10)) $((H * 4 / 10)) $((W * 9 / 10)) $((H * 4 / 10)) 200
sleep 2
tap $((W / 2)) $((H * 4 / 10)) # the sleeve in the middle
check "a record plays" 'wait_for 30 playing'
sleep 6; picture 04-playing
a=$(position); sleep 7; b=$(position)
check "the needle moves ($a, $b)" '[ -n "$a" ] && awk "BEGIN { exit !($b > $a + 3) }"'

# Out of sight
adb shell input keyevent KEYCODE_HOME; sleep 5
a=$(position); sleep 7; b=$(position)
check "plays on in the background ($a, $b)" 'awk "BEGIN { exit !($b > $a + 3) }"'
check "a foreground service" 'adb shell dumpsys activity services $app | grep -q "isForeground=true"'
a=$(track); adb shell input keyevent KEYCODE_MEDIA_NEXT
check "next song from the headphones" 'wait_for 15 "[ \"\$(track)\" -gt \"$a\" ]"'
sleep 3; adb shell input keyevent KEYCODE_MEDIA_PAUSE
check "pause from the headphones" 'wait_for 10 paused'
adb shell input keyevent KEYCODE_MEDIA_PLAY
check "play from the headphones" 'wait_for 10 playing'
adb shell cmd statusbar expand-notifications; sleep 3; picture 05-notification
adb shell cmd statusbar collapse
button() { adb shell dumpsys notification --noredact | grep -q "\"$1\" ->"; }
check "an English notification" 'button "Next song"'

# The system takes the librarians away
adb shell "kill -9 \$(pidof $app:catalogue) \$(pidof $app:covers)"
check "the librarians come back" 'wait_for 60 "[ \"\$(adb shell ps -A -o NAME | grep -cE \"$app:(catalogue|covers)\")\" = 2 ]"'
check "and the music did not notice" playing
adb shell am start -n $app/.JukeboxActivity; sleep 5; picture 06-back

# However the tablet is held, the jukebox does not stand up.
turn 1; sleep 7; picture 07-turned
check "turned, and still on its side" wide
check "and plays on" playing
turn 0; sleep 6; picture 08-turned-back
check "turned back, and still on its side" wide
check "Back returns to the shelf" 'adb shell input keyevent KEYCODE_BACK; wait_for 10 "! playing"'
sleep 3; picture 09-shelf
adb shell input keyevent KEYCODE_BACK; sleep 2
check "Back on the shelf goes home, the program stays" 'alive && ! adb shell dumpsys activity activities | grep -E "mResumedActivity|topResumedActivity" | grep -q $app'

folder() { # write the choice of a folder and of a language down and start again
  adb shell am force-stop $app; adb shell rm -f $home/session.json $home/settings.json.bak
  echo "{\"root\":\"/storage/emulated/0/Music/Jukebox/$1\",\"sounds\":false,\"endless\":true,\"language\":\"${2:-en}\"}" > settings.json
  adb push settings.json $home/settings.json > /dev/null
  adb shell "chown \$(stat -c %u:%g $home) $home/settings.json; chmod 600 $home/settings.json; restorecon $home/settings.json"
  adb shell am start -W -n $app/.JukeboxActivity
  sleep 12
}

# Two short records follow each other, out of sight too. This time through OpenGL.
adb push "$music/Dora - Single.opus" /sdcard/Music/Jukebox/Clara/ > /dev/null
adb shell setprop debug.jukebox.render gl
folder Clara; picture 10-gl-shelf
tap $((W / 2)) $((H * 4 / 10))
check "plays with OpenGL" 'wait_for 30 playing'
sleep 1; picture 11-gl-playing
first=$(session | sed -n 's/.*"album":"\([^"]*\)".*/\1/p')
adb shell input keyevent KEYCODE_HOME
check "the next record in the background" 'wait_for 40 "session | grep album | grep -qv \"$first\""'
check "and it plays" 'wait_for 15 playing'

# A crash: the needle returns to its place.
folder Anna ru
tap $((W / 2)) $((H * 4 / 10)); wait_for 30 playing; sleep 8
next=$(sed -n 's/.*name="next">\(.*\)<.*/\1/p' "$(dirname "$0")/../../android/res/values-ru/strings.xml")
check "the notification follows the language" 'button "$next"'
adb shell "kill -SEGV \$(pidof $app)"; sleep 4
check "a crash leaves a mark" 'adb shell ls $home/crashed > /dev/null 2>&1'
adb shell am start -W -n $app/.JukeboxActivity
check "after a crash the record goes on" 'wait_for 40 playing'
sleep 4; picture 12-after-crash
log > "$out/jukebox.log"; adb logcat -d > "$out/logcat.txt"
check "no crash of our own" '[ "$(grep -c "Fatal signal" "$out/logcat.txt")" -le 1 ] && ! grep -q "FATAL EXCEPTION" "$out/logcat.txt"'
check "nobody else stopped the librarians" '[ "$(grep -c "librarian stopped" "$out/jukebox.log")" -le 2 ]'
cat "$out/jukebox.log"
grep -aE "ANR in|Fatal signal|FATAL EXCEPTION|DornixJukebox|Reason: |Timeout executing" "$out/logcat.txt" | head -40
echo; cat "$out/result.txt"
! grep -q ^WRONG "$out/result.txt"
