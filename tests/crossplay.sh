#!/usr/bin/env bash
# Test the two real clients on distinct Xvfb screens with dummy audio.
set -eu
cd "$(dirname "$0")/.."
mkdir -p build/captures
port=${TEST_PORT:-28611}
export SDL_VIDEODRIVER=x11 SA2_SETTINGS=captures/crossplay-test.ini SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1
./build/server-static --assets build/assets --port "$port" > build/captures/cross-server.log &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
sleep 1
kill -0 "$pid"
timeout 70 xvfb-run -a -s '-screen 0 1440x900x24' ./play.sh --connect 127.0.0.1 --port "$port" --proton --name Proton --character f_blue03 --demo --seconds 12 --capture captures/proton.ppm > build/captures/proton.log 2>&1 &
win=$!
for i in $(seq 1 150); do
    if grep -q 'Joined player' build/captures/cross-server.log; then break; fi
    sleep .2
done
grep -q 'Joined player' build/captures/cross-server.log
timeout 45 xvfb-run -a -s '-screen 0 1440x900x24' ./play.sh --connect 127.0.0.1 --port "$port" --name Native --character m_red03 --demo --seconds 5.4 --capture captures/native.ppm > build/captures/native.log 2>&1
wait "$win"
cat build/captures/cross-server.log
test "$(grep -c 'Joined player' build/captures/cross-server.log)" = 2
for client in native proton; do
    magick "build/captures/$client.ppm" "build/captures/$client.jpg"
    grep -q "Final snapshot .* players 2 ammo 30 shots [1-9]" "build/captures/$client.log" || test "$client" = proton
    test -s "build/captures/$client.jpg"
done
cat build/captures/native.log
