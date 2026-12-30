#!/usr/bin/env bash
# Local only. Run after packaging both clients and building the native server and game data.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
proton="${PROTON_DIR:-$HOME/.local/share/Steam/compatibilitytools.d/Proton-GE Latest}"
proton=$(realpath "$proton")
test -x "$proton/proton" && test -x "$proton/files/bin/wineserver" || {
    echo 'Set PROTON_DIR to an installed Proton directory.' >&2
    exit 1
}
test -x build/sa2-server && test -s build/assets/warehouse.txt || {
    echo 'Build the local server and game data first.' >&2
    exit 1
}
mkdir -p work
out=$(mktemp -d "$root/work/gameplay-release.XXXXXX")
echo "Gameplay release evidence: $out"
tmp="$out/run"
mkdir -p "$tmp"/{linux,windows,home,steam,prefix,runtime}
chmod 700 "$tmp/runtime"
server=
cleanup() {
    cd "$out"
    if [[ -n $server ]]; then
        kill "$server" 2>/dev/null || true
        wait "$server" 2>/dev/null || true
    fi
    if [[ -f $tmp/windows/build/gameplay.log ]]; then
        mv "$tmp/windows/build/gameplay.log" windows.log
    fi
    if [[ -d $tmp/prefix/pfx ]]; then
        WINEPREFIX="$tmp/prefix/pfx" timeout 20 "$proton/files/bin/wineserver" -w || {
            echo "Proton is still active. Kept its temporary files in $tmp" >&2
            return 1
        }
    fi
    rm -rf -- "$tmp"
}
trap cleanup EXIT
trap 'exit 130' INT TERM
(cd dist/clients && sha256sum -c SHA256SUMS && cat SHA256SUMS) > "$out/packages.log"
tar -xzf dist/clients/SA2-Linux-x86_64.tar.gz -C "$tmp/linux" build/sa2-client
unzip -q dist/clients/SA2-Windows-x86_64.zip build/sa2-client.exe build/SDL2.dll -d "$tmp/windows"
port=$(python3 -I -c 'import socket
with socket.socket() as sock:
    sock.bind(("127.0.0.1", 0))
    print(sock.getsockname()[1])')
export HOME="$tmp/home" TMPDIR="$tmp" XDG_RUNTIME_DIR="$tmp/runtime"
unset SA2_ROOM
build/sa2-server --bind 127.0.0.1 --port "$port" --fill 2 --assets "$root/build/assets" > "$out/server.log" 2>&1 &
server=$!
for _ in {1..100}; do
    grep -Fq "listening on 127.0.0.1:$port," "$out/server.log" && break
    kill -0 "$server"
    sleep .1
done
grep -Fq "listening on 127.0.0.1:$port," "$out/server.log"
for platform in linux windows; do
    cd "$tmp/$platform/build"
    ln -s "$root/build/assets" assets
    args=(--host 127.0.0.1 --port "$port" --name "$platform" --room "$platform" --map WareHouse
          --quick --demo --max-graphics --width 1280 --height 720 --seconds 2.7 --capture frame.ppm)
    if [[ -f assets/TRG21/weapon.bin ]]; then
        args+=(--primary TRG21)
    fi
    run=(env -i PATH="$PATH" HOME="$HOME" TMPDIR="$TMPDIR" XDG_RUNTIME_DIR="$XDG_RUNTIME_DIR"
         LANG=C.UTF-8 SDL_VIDEODRIVER=x11 SDL_AUDIODRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1
         SA2_SETTINGS=gameplay.ini xvfb-run -a -s '-screen 0 1440x900x24')
    if [[ $platform == linux ]]; then
        "${run[@]}" timeout -k 5 60 ./sa2-client "${args[@]}" > "$out/linux.log" 2>&1
    else
        # Redirect inside the prefix, since Proton can discard Windows stdout.
        "${run[@]}" timeout -k 5 150 env STEAM_COMPAT_CLIENT_INSTALL_PATH="$tmp/steam" \
            STEAM_COMPAT_DATA_PATH="$tmp/prefix" SteamAppId=0 PROTON_USE_WINED3D=1 \
            PROTON_NO_ESYNC=1 PROTON_NO_FSYNC=1 "$proton/proton" run cmd.exe /c \
            "sa2-client.exe ${args[*]} > gameplay.log 2>&1" > "$out/proton.log" 2>&1
        mv gameplay.log "$out/windows.log"
    fi
    mv frame.ppm "$out/$platform.ppm"
    grep -q "Joined Warehouse as $platform " "$out/$platform.log"
    grep -E 'Final snapshot [0-9]+ players 2 ammo [0-9]+ shots [1-9]' "$out/$platform.log"
    if [[ -f assets/TRG21/weapon.bin ]]; then
        grep -q "primary TRG21" "$out/$platform.log"
        grep -q "ammo 4 shots 1" "$out/$platform.log"
    fi
    python3 -I - "$out/$platform.ppm" <<'PY'
import sys
with open(sys.argv[1], 'rb') as frame:
    assert frame.readline().strip() == b'P6'
    assert frame.readline().split() == [b'1280', b'720']
    assert frame.readline().strip() == b'255'
    rgb = frame.read()
    assert len(rgb) == 1280 * 720 * 3
    assert len(set(rgb[::23])) > 80, 'Unexpected flat frame'
    from pathlib import Path
    if Path('assets/TRG21/weapon.bin').exists():
        def pixel(x):
            start = 3 * (360 * 1280 + x)
            return tuple(rgb[start:start+3])
        assert pixel(100) == pixel(1180) == (0, 0, 0), 'Scope border missing'
        r, g, b = pixel(640)
        assert r > 215 and max(g, b) < 35, 'Scope center missing'
PY
done
test "$(grep -c 'Joined player' "$out/server.log")" -eq 2
echo 'Both packaged clients joined a local bot match, fired and rendered a frame.'
