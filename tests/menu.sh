#!/usr/bin/env bash
# Exercise the menu inside a new, isolated X display only.
set -eu
if [[ ${1-} != "--inside-xvfb" ]]; then
    exec xvfb-run -a -s '-screen 0 1440x900x24' bash "$0" --inside-xvfb
fi
programs=$(cd "$(dirname "$0")/../build" && pwd)
cd "${SA2_TEST_DATA:-$programs}"
mkdir -p captures
export SA2_SETTINGS="captures/menu-$$.ini"
export SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1
"$programs/sa2-server" --fill 0 --port 28614 > captures/menu-server.log &
server=$!
"$programs/sa2-client" --host 127.0.0.1 --port 28614 > captures/menu.log 2>&1 &
game=$!
trap 'kill "$game" "$server" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$server"
wait_window() {
    id=$(timeout 25 xdotool search --sync --onlyvisible --name "Sudden Attack 2   /   $1" | head -1)
    test -n "$id"
    xdotool windowfocus "$id"
    sleep 1
}
snap() {
    sleep .5
    magick import -window "$id" "captures/$1.jpg"
}
wait_window Lobby
snap lobby
xdotool mousemove --window "$id" 676 32 click 1
snap directory
xdotool key Escape
sleep .4
xdotool key i
snap weapons
xdotool mousemove --window "$id" 854 193 click 1
sleep .4
xdotool mousemove --window "$id" 225 410 click 4 mousedown 1 mousemove_relative 95 0 mouseup 1
snap preview
xdotool mousemove --window "$id" 980 489 click 1
snap ak-equipped
xdotool key Escape
sleep .4
xdotool key c
snap characters
xdotool mousemove --window "$id" 685 120 click 1
sleep .4
xdotool mousemove --window "$id" 666 408 click 1
snap leona
sleep .7
xdotool key Return
sleep .3
xdotool key o
snap options
# Adjust the full preset and verify that display rollback discards all trial values.
click_at() {
    xdotool mousemove --window "$id" "$1" "$2" click 1
    sleep .3
}
click_at 698 272
snap high-preset
click_at 845 187
xdotool key Return
snap confirmation
xdotool key Escape
sleep .5
test ! -f "$SA2_SETTINGS"
xdotool key o
sleep .4
# From the default 62 FPS, one click on the right arrow selects Uncapped.
click_at 845 299
snap uncapped
click_at 456 308
snap sound
click_at 845 327
click_at 456 337
snap bindings
click_at 777 216
xdotool key t
sleep .3
xdotool key Return
sleep .5
grep -qx 'gunStyle=1' "$SA2_SETTINGS"
grep -qx 'profile0.bind0=23' "$SA2_SETTINGS"
grep -qx 'quality=1' "$SA2_SETTINGS"
grep -qx 'fps=3' "$SA2_SETTINGS"
sleep .2
xdotool key m
snap maps
xdotool mousemove --window "$id" 408 180 click 1
sleep .6
xdotool key Return
wait_window 'Cross Counter'
for i in $(seq 1 100); do
    if grep -q 'Joined' captures/menu.log; then break; fi
    sleep .2
done
grep 'Joined Cross Counter.*Leona' captures/menu.log
snap selected
xdotool key n
snap replace
xdotool key Escape
sleep .4
xdotool key 2
sleep 1.2
snap pistol
xdotool click 1
sleep .25
xdotool keydown r
sleep .14
xdotool keyup r
snap reload
xdotool key 3
sleep 1
snap knife
xdotool click 1
snap slash
sleep .8
xdotool click 3
snap stab
xdotool key 1
sleep 1.5
xdotool key Return
sleep .2
xdotool type 'Hello team'
xdotool key Return
snap chat
grep -q 'Equipped USP45' captures/menu.log
grep -q 'Equipped Gurkha' captures/menu.log
grep -q "primary AK47" captures/menu.log
grep -q "Equipped AK47" captures/menu.log
xdotool key Escape
snap pause
click_at 30 35
snap outside
click_at 640 284
snap ingame-options
xdotool key Escape
sleep .5
kill -0 "$game"
sleep .5
xdotool keydown Tab
snap scoreboard
xdotool keyup Tab
xdotool key Escape
sleep .3
xdotool key Return
snap leave
xdotool key Escape
sleep .3
click_at 640 335
sleep .4
xdotool key Return
wait_window Lobby
snap returned
xdotool key Escape
sleep .5
xdotool key Return
wait "$game"
cat captures/menu.log
