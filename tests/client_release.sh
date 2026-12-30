#!/usr/bin/env bash
# Run the extracted Linux executable and the extracted Windows executable under
# Proton on an isolated display. No game files or configured server are required.
set -euo pipefail
if [[ ${1-} != --inside ]]; then
    exec xvfb-run -a -s '-screen 0 1440x900x24' bash "$0" --inside
fi
tests=$(cd "$(dirname "$0")" && pwd)
cd "$tests/../dist/clients"
sha256sum -c SHA256SUMS
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
mkdir -p "$scratch"/{linux,windows,steam,prefix}
tar -xzf SA2-Linux-x86_64.tar.gz -C "$scratch/linux"
unzip -q SA2-Windows-x86_64.zip -d "$scratch/windows"
export SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1
export STEAM_COMPAT_CLIENT_INSTALL_PATH="$scratch/steam" STEAM_COMPAT_DATA_PATH="$scratch/prefix"
export SteamAppId=0 PROTON_USE_WINED3D=1 PROTON_NO_ESYNC=1 PROTON_NO_FSYNC=1
proton="${PROTON_DIR:-$HOME/.local/share/Steam/compatibilitytools.d/Proton-GE Latest}/proton"
test -x "$proton"
for platform in linux windows; do
    cd "$scratch/$platform"
    test -s Bullet-LICENSE.txt
    test ! -e build/master.cfg
    test ! -e build/assets
    test ! -e play.py
    test ! -e build/python.exe
    cd build
    if [[ $platform == linux ]]; then
        timeout 40 ../play.sh --smoke-test
        python3 "$tests/client_connection.py" "$PWD/sa2-client"
    else
        timeout 150 "$proton" run "$PWD/sa2-client.exe" --smoke-test
        python3 "$tests/client_connection.py" "$proton" run "$PWD/sa2-client.exe"
        # Let Proton finish writing the throwaway prefix before removing it.
        WINEPREFIX="$scratch/prefix/pfx" timeout 40 "$(dirname "$proton")/files/bin/wineserver" -w
    fi
    python3 - "$platform" <<'PY'
import sys
with open('sa2-smoke.ppm', 'rb') as frame:
    assert frame.readline() == b'P6\n'
    w, h = map(int, frame.readline().split())
    assert w >= 800 and h >= 500 and frame.readline() == b'255\n'
    rgb = frame.read()
    assert len(rgb) == w*h*3
    mid = 3*((h//2)*w+w//2)
    pixel = rgb[mid:mid+3]
    assert all(abs(a-b) <= 3 for a,b in zip(pixel, (64,161,233))), list(pixel)
    print(sys.argv[1], 'client rendered the expected frame', w, h, list(pixel))
PY
done
