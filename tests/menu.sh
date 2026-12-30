#!/usr/bin/env bash
# Exercise the menu inside a new, isolated X display only.
set -eu
if [[ ${1-} != "--inside-xvfb" ]]; then
    exec xvfb-run -a -s '-screen 0 1440x900x24' bash "$0" --inside-xvfb
fi
cd "$(dirname "$0")/../build"
mkdir -p captures
export SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1
./sa2-server --fill 0 --port 28614 > captures/menu-server.log &
server=$!
./sa2-client --port 28614 > captures/menu.log 2>&1 &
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
xdotool key c
snap characters
xdotool mousemove --window "$id" 677 335 click 1
sleep .7
xdotool key Return
sleep .3
xdotool key o
snap options
xdotool key Escape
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
xdotool key 1
sleep 1.5
xdotool key Return
sleep .2
xdotool type 'Hello team'
xdotool key Return
snap chat
grep -q 'Equipped USP45' captures/menu.log
grep -q 'Equipped Gurkha' captures/menu.log
xdotool key Escape
snap pause
kill -0 "$game"
xdotool key Escape
sleep .5
xdotool keydown Tab
snap scoreboard
xdotool keyup Tab
xdotool key Escape
sleep .3
xdotool key q
wait_window Lobby
snap returned
xdotool key Escape
sleep .5
xdotool key Return
wait "$game"
cat captures/menu.log
