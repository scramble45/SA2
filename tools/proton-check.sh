#!/usr/bin/env bash
# Compare stock startup on a private desktop without reaching any external services.
set -eu
cd "$(dirname "$0")/.."
proton=${PROTON_DIR:-"$HOME/.local/share/Steam/compatibilitytools.d/Proton-GE Latest"}
game=${SA2_GAME_DIR:-"$PWD/work/SuddenAttack2"}
case "${1:-}" in
    launcher) exe=SuddenAttack2.exe ;;
    win32) exe=Binaries/Win32/SA2.exe ;;
    local-lobby32) exe=Binaries/Win32/SA2.exe ;;
    local-lobby) exe=Binaries/Win64/SA2.exe ;;
    windows-check) exe=SA2-Startup-Check.exe ;;
    win64) exe=Binaries/Win64/SA2.exe ;;
    *) echo 'Usage: tools/proton-check.sh launcher|win32|win64|local-lobby|local-lobby32|windows-check [game arguments...]' >&2; exit 2 ;;
esac
test -x "$proton/proton" && test -d "$game/Binaries" || { echo "Missing Proton or game files" >&2; exit 1; }
redists=()
if [[ ${SA2_STEAM_REDIST:-0} == 1 ]]; then
    base=${STEAM_REDIST_DIR:-"$HOME/.local/share/Steam/steamapps/common/Steamworks Shared/_CommonRedist"}
    for part in DirectX/Jun2010 vcredist/{2010,2012,2013}; do
        test -d "$base/$part" || { echo "Missing Steam runtime $part" >&2; exit 1; }
        redists+=(--ro-bind "$base/$part" "/redist/$part")
    done
fi
case ${SA2_WINDOWS_VERSION:-} in
    ""|win7|win8|win81|win10|win11) ;;
    *) echo "Unsupported Windows compatibility profile" >&2; exit 2 ;;
esac
graphics=(--setenv LIBGL_ALWAYS_SOFTWARE 1 --setenv PROTON_USE_WINED3D 1)
if [[ -n ${SA2_RENDER_NODE:-} ]]; then
    [[ $SA2_RENDER_NODE =~ ^/dev/dri/renderD[0-9]+$ && -c $SA2_RENDER_NODE ]] ||
        { echo "Expected a GPU render node in /dev/dri" >&2; exit 2; }
    # DXVK needs read-only driver metadata and a render device, not the host desktop.
    graphics=(--ro-bind /sys /sys --dev-bind "$SA2_RENDER_NODE" "$SA2_RENDER_NODE"
              --setenv DXVK_LOG_LEVEL info --setenv DXVK_LOG_PATH /local)
fi
mode=$1
shift
if [[ $mode == local-lobby* ]]; then
    # Preserve game options but keep the measured endpoint unambiguous.
    for option in "$@"; do
        case "${option,,}" in
            -lobbyserverip=*|-lobbyserverport=*|-messengerserverdomain=*)
                echo "The local lobby test supplies its own loopback endpoints." >&2
                exit 2 ;;
        esac
    done
fi
run=$(mktemp -d "$PWD/work/probe-$mode-XXXXXX")
if [[ $mode == local-lobby* ]]; then
    test -x build/server-static || { echo "Build the static server first"; exit 1; }
    # Use the same Windows network stack to verify the listener in this prefix.
    (cd dist/clients && sha256sum --check SHA256SUMS)
    unzip -q dist/clients/SA2-Windows-x86_64.zip build/sa2-client.exe build/SDL2.dll -d "$run"
    cp build/server-static "$run/server"
    mkdir -p "$run/assets"
    cp build/assets/{warehouse,navigation}.txt "$run/assets/"
    set -- -LobbyServerIP=127.0.0.1 -LobbyServerPort=7450 -MessengerServerDomain=127.0.0.1 "$@"
fi
printf 'Test artifacts in %s\n' "$run"
mkdir -p "$run"/{pfx,home,steam,game/SA2Game/Logs}
# Proton needs a writable dist.lock. Protect the originals, including logs.
cp -a --reflink=auto "$proton/." "$run/proton"
cp -a --reflink=auto "$game"/{Binaries,SuddenAttack2.*,nmcogame.dll} "$run/game/"
if [[ $mode == windows-check ]]; then
    cp "build/$exe" "$run/game/"
fi
test -f "$run/game/$exe"
# The Win64 splash starts at y=809 and extends to y=1014 even on a shorter desktop.
desktop=1920x1080x24
exec bwrap --die-with-parent --new-session --unshare-all --hostname localhost --clearenv \
    --ro-bind /usr /usr --ro-bind /etc /etc --symlink /usr/bin /bin \
    --symlink /usr/lib /lib --symlink /usr/lib /lib64 --proc /proc --dev /dev \
    --tmpfs /tmp --tmpfs /run --dir /run/user --dir /run/user/1000 \
    --setenv XDG_RUNTIME_DIR /run/user/1000 --setenv PATH /usr/bin:/bin \
    --setenv HOME /local/home --setenv USER player --setenv LANG C.UTF-8 \
    --bind "$run" /local --ro-bind "$game/Engine" /local/game/Engine \
    --ro-bind "$game/SA2Game/Content" /local/game/SA2Game/Content \
    --ro-bind "$game/SA2Game/Script" /local/game/SA2Game/Script \
    --ro-bind "$game/SA2Game/Localization" /local/game/SA2Game/Localization \
    --ro-bind "$game/SA2Game/Splash" /local/game/SA2Game/Splash \
    --chdir /local/game --setenv STEAM_COMPAT_DATA_PATH /local/pfx \
    --setenv STEAM_COMPAT_CLIENT_INSTALL_PATH /local/steam \
    --setenv SteamAppId 0 --setenv SteamGameId 0 --setenv PROTON_LOG 1 \
    --setenv SA2_WINDOWS_VERSION "${SA2_WINDOWS_VERSION:-}" \
    --setenv SA2_C_DRIVE "${SA2_C_DRIVE:-0}" "${redists[@]}" \
    --setenv PROTON_LOG_DIR /local "${graphics[@]}" \
    xvfb-run -a -s "-screen 0 $desktop" /bin/bash -c '
    ip address show lo
    if [[ -d /redist ]]; then
        setup_runtime() {
            local name=$1
            shift
            mkdir -p "/local/setup/$name"
            echo "Checking Steam runtime $name"
            if ! PROTON_LOG_DIR="/local/setup/$name" timeout 150 /local/proton/proton run "$@" \
                     > "/local/setup/$name/installer.log" 2>&1; then
                echo "Installation of $name failed. See setup/$name."
                exit 1
            fi
        }
        setup_runtime DirectX /redist/DirectX/Jun2010/DXSETUP.exe /silent
        for year in 2010 2012 2013; do
            for arch in x86 x64; do
                setup_runtime "VC-$year-$arch" "/redist/vcredist/$year/vcredist_$arch.exe" /quiet /norestart
            done
        done
    fi
    if [[ -n $SA2_WINDOWS_VERSION ]]; then
        mkdir /local/profile
        if ! PROTON_LOG_DIR=/local/profile timeout 90 /local/proton/proton run winecfg -v "$SA2_WINDOWS_VERSION" > /local/profile.log 2>&1 ||
           ! PROTON_LOG_DIR=/local/profile timeout 30 /local/proton/proton run winecfg -v >> /local/profile.log 2>&1 ||
           ! grep -qx "$SA2_WINDOWS_VERSION" <(cat /local/profile.log /local/profile/steam-0.log | tr -d "\r"); then
            echo "Could not confirm the requested Windows profile."
            tail -12 /local/profile.log
            exit 1
        fi
        echo "Confirmed Proton compatibility profile $SA2_WINDOWS_VERSION"
    fi
    if test -x /local/server; then
        SA2_LOG_CONNECTIONS=1 /local/server --assets /local/assets --bind 127.0.0.1 --port 7450 > /local/server.log 2>&1 &
        server=$!
        sleep 1
        kill -0 "$server" || { cat /local/server.log; exit 1; }
        cat /local/server.log
        cd /local/build
        if ! timeout 90 /local/proton/proton run "$PWD/sa2-client.exe" --check-server \
                --host 127.0.0.1 --port 7450 > /local/control.log 2>&1 ||
           ! grep -q "SA2R4 directory OK" sa2-client.log; then
            echo "Lobby control failed. Stock client test inconclusive."
            cat /local/control.log
            exit 1
        fi
        before=$(grep -c "^Accepted a TCP connection" /local/server.log)
        [[ $before == 1 ]] || { echo "Unexpected control connection count: $before"; exit 1; }
        echo "Windows control reached the directory on 127.0.0.1:7450"
        cd /local/game
    fi
    exe=$1
    if [[ $SA2_C_DRIVE == 1 ]]; then
        if ! test -d /local/pfx/pfx/drive_c; then
            mkdir -p /local/setup/prefix
            PROTON_LOG_DIR=/local/setup/prefix timeout 90 /local/proton/proton run winecfg -v \
                > /local/setup/prefix/init.log 2>&1 || exit 1
        fi
        install=/local/pfx/pfx/drive_c/SuddenAttack2
        cp -R --reflink=auto /local/game "$install" || exit 1
        exe="$install/${1#/local/game/}"
        echo "Testing a private C: installation"
    fi
    cd "$(dirname "$exe")" || exit 1
    game_root=$PWD
    shift
    /local/proton/proton run "$exe" "$@" > /local/stdout 2>&1 &
    p=$!
    polls=15
    [[ $exe == */SA2-Startup-Check.exe ]] && polls=30
    for i in $(seq 1 "$polls"); do
        sleep 2
        xwininfo -root -tree > /local/windows.$i
        if ! kill -0 $p 2>/dev/null; then wait $p; echo "Proton exit $?" | tee /local/result; break; fi
        if (( i % 2 == 0 )); then import -window root /local/screen$i.jpg; fi
    done
    grep -hiE "error|warning|Sudden|SA2" /local/windows.* | sort -u
    tail -c 800 /local/stdout
    if [[ $exe == */SA2-Startup-Check.exe ]]; then
        cat "$game_root"/SA2-check-*.txt
        grep -q "^Additional TCP connections:" "$game_root"/SA2-check-*.txt || exit 1
        grep -q "^Additional TCP connections: 0" "$game_root"/SA2-check-*.txt && exit 3
    fi
    if test -f /local/server.log; then
        kill -0 "$server" || { echo "Server stopped. Test inconclusive."; exit 1; }
        after=$(grep -c "^Accepted a TCP connection" /local/server.log)
        echo "Stock client TCP connections to the lobby: $((after-before))" | tee -a /local/result
        kill "$server"
        test "$after" -gt "$before" || exit 3
    fi
' -- "/local/game/$exe" "$@"
