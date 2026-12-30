#!/usr/bin/env bash
# Compare stock startup on a private desktop without reaching any external services.
set -eu
cd "$(dirname "$0")/.."
proton=${PROTON_DIR:-"$HOME/.local/share/Steam/compatibilitytools.d/Proton-GE Latest"}
game="$PWD/work/SuddenAttack2"
case "${1:-}" in
    launcher) exe=SuddenAttack2.exe ;;
    win32) exe=Binaries/Win32/SA2.exe ;;
    local-lobby) exe=Binaries/Win64/SA2.exe ;;
    win64) exe=Binaries/Win64/SA2.exe ;;
    *) echo 'Usage: tools/proton-check.sh launcher|win32|win64|local-lobby [game arguments...]' >&2; exit 2 ;;
esac
test -x "$proton/proton" && test -f "$game/$exe" || { echo "Missing Proton or game files" >&2; exit 1; }
run=$(mktemp -d "$PWD/work/probe-$1-XXXXXX")
mode=$1
shift
if [[ $mode == local-lobby ]]; then
    test -x build/server-static || { echo "Build the static server first"; exit 1; }
    cp build/server-static "$run/server"
    mkdir -p "$run/assets"
    cp build/assets/{warehouse,navigation}.txt "$run/assets/"
    set -- -LobbyServerIP=127.0.0.1 -LobbyServerPort=7450 -MessengerServerDomain=127.0.0.1
fi
printf 'Test artifacts in %s\n' "$run"
mkdir -p "$run"/{pfx,home,steam,game/SA2Game/Logs}
# Proton needs a writable dist.lock. Protect the originals, including logs.
cp -a --reflink=auto "$proton/." "$run/proton"
cp -a --reflink=auto "$game"/{Binaries,SuddenAttack2.*,nmcogame.dll} "$run/game/"
exec bwrap --die-with-parent --new-session --unshare-all --clearenv \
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
    --setenv PROTON_LOG_DIR /local --setenv LIBGL_ALWAYS_SOFTWARE 1 \
    xvfb-run -a -s '-screen 0 1280x800x24' /bin/bash -c '
    ip address show lo
    if test -x /local/server; then
        SA2_LOG_CONNECTIONS=1 /local/server --assets /local/assets --bind 127.0.0.1 --port 7450 > /local/server.log 2>&1 &
        server=$!
        sleep 1
        kill -0 "$server" || { cat /local/server.log; exit 1; }
        cat /local/server.log
    fi
    cd "$(dirname "$1")"
    exe="$PWD/$(basename "$1")"
    shift
    /local/proton/proton run "$exe" "$@" > /local/stdout 2>&1 &
    p=$!
    for i in $(seq 1 15); do
        sleep 2
        xwininfo -root -tree > /local/windows.$i
        if ! kill -0 $p 2>/dev/null; then wait $p; echo "Proton exit $?"; break; fi
        if (( i % 2 == 0 )); then import -window root /local/screen$i.jpg; fi
    done
    grep -hiE "error|warning|Sudden|SA2" /local/windows.* | sort -u
    tail -c 800 /local/stdout
    if test -f /local/server.log; then
        cat /local/server.log
        kill "$server"
    fi
' -- "/local/game/$exe" "$@"
