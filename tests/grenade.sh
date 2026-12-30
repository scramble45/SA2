#!/usr/bin/env bash
# Run a physical key and mouse sequence only inside an isolated display.
set -euo pipefail
if [[ ${1-} != "--inside-xvfb" ]]; then
    exec xvfb-run -a -s '-screen 0 1440x900x24' bash "$0" --inside-xvfb "$@"
fi
cd "$(dirname "$0")/.."
if [[ ${2-} == --proton ]]; then
    root=$PWD
    d=$(mktemp -d "$PWD/work/gnwin.XXXXXX")
    mkdir "$d/steam" "$d/prefix"
    export STEAM_COMPAT_CLIENT_INSTALL_PATH="$d/steam" STEAM_COMPAT_DATA_PATH="$d/prefix" SteamAppId=0
    export PROTON_USE_WINED3D=1 PROTON_NO_ESYNC=1 PROTON_NO_FSYNC=1
    proton="${PROTON_DIR:-$HOME/.local/share/Steam/compatibilitytools.d/Proton-GE Latest}/proton"
    unzip -q dist/clients/SA2-Windows-x86_64.zip -d "$d"
    cd "$d/build"
    ln -s "$root/build/assets" assets
    ln -s "$root/build/sa2-server" sa2-server
    echo "$PWD"
else
    cd build
fi
mkdir -p captures
export SA2_SETTINGS=captures/g400-test.ini SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1
./sa2-server --fill 0 --port 28615 >captures/g400-server.log &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
for _ in {1..100}; do
    grep -q 'listening' captures/g400-server.log && break
    sleep .05
done
args=(--host 127.0.0.1 --port 28615 --quick --seconds 11 --name Grenadier --map WareHouse)
if [[ ${2-} == --proton ]]; then
    timeout 80 "$proton" run cmd.exe /c "sa2-client.exe ${args[*]} >captures/g400-client.log 2>&1" >proton.log 2>&1 &
else
    ./sa2-client "${args[@]}" >captures/g400-client.log 2>&1 &
fi
game=$!
trap 'kill "$game" "$server" 2>/dev/null || true' EXIT
for _ in {1..300}; do
    grep -qs 'Joined ' captures/g400-client.log && break
    kill -0 "$game"
    sleep .1
done
id=$(xdotool search --onlyvisible --name 'Sudden Attack 2' | head -1)
xdotool windowfocus "$id"
sleep .5
xdotool key 4
sleep 1
magick import -window "$id" captures/g400-equipped.jpg
for _ in {1..6}; do
    xdotool mousemove_relative -- 0 220
    sleep .08
done
xdotool mousedown 1
sleep 1
xdotool key Escape
sleep .7
xdotool key Escape
sleep .6
if grep -q 'Threw G400' captures/g400-client.log; then
    echo 'Opening the menu released a held grenade' >&2
    exit 1
fi
xdotool mouseup 1
wait "$game"
cat captures/g400-client.log
test "$(grep -c 'Threw G400' captures/g400-client.log)" -eq 1
grep -q 'Grenadier   G400   Grenadier' captures/g400-client.log
grep -q 'shots 0 hp 0' captures/g400-client.log
