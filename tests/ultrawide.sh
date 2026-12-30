#!/usr/bin/env bash
# Test both native resolutions in an isolated X server without touching player settings.
set -eu
if [[ ${1-} != --inside ]]; then
    exec xvfb-run -a -s '-screen 0 3440x1440x24' bash "$0" --inside
fi
programs=$(cd "$(dirname "$0")/../build" && pwd)
cd "${SA2_TEST_DATA:-$programs}"
mkdir -p captures
export SDL_AUDIODRIVER=dummy SDL_VIDEODRIVER=x11 LIBGL_ALWAYS_SOFTWARE=1
export SA2_SETTINGS="captures/wide-$$.ini"
"$programs/sa2-server" --fill 0 --port 28618 > captures/wide-server.log &
server=$!
trap 'kill "$server" 2>/dev/null || true' EXIT
for pair in 3440x1440 1920x1080; do
    w=${pair%x*}
    h=${pair#*x}
    "$programs/sa2-client" --host 127.0.0.1 --seconds 1 --width "$w" --height "$h" --port 28618 --capture "captures/play-$pair.ppm" > "captures/play-$pair.log"
    grep 'Final snapshot' "captures/play-$pair.log"
    test "$(magick identify -format %wx%h "captures/play-$pair.ppm")" = "$pair"
done
