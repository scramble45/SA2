#!/usr/bin/env bash
# Exercise the installed maps in the real Linux client on a private virtual display.
set -eu
programs=$(cd "$(dirname "$0")/../build" && pwd)
cd "${SA2_TEST_DATA:-$programs}"
mkdir -p captures
port=${TEST_PORT:-28610}
"$programs/sa2-server" --port "$port" > captures/server.log &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$pid"
export SA2_SETTINGS=captures/maps-test.ini SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1
images=()
for map in WareHouse CrossCounter Duo 3Supply ASupply CastleTown MGarden Mansion NigerDelta RadarSite Salvatore StormVill Waterfall; do
    echo "$map"
    images+=("captures/$map.jpg")
    timeout 40 xvfb-run -a -s '-screen 0 1440x900x24' "$programs/sa2-client" --host 127.0.0.1 --port "$port" --room "$map" --map "$map" --demo --seconds 1.75 --capture "captures/$map.ppm" > "captures/$map.log"
    grep 'Final snapshot .* players 2 ammo 2[0-9] shots [1-9]' "captures/$map.log"
    magick "captures/$map.ppm" -resize 640x360 "captures/$map.jpg"
done
magick montage "${images[@]}" -geometry 384x216+3+3 -background '#13171c' -tile 3x captures.jpg
