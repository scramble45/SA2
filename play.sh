#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
args=()
proton=false
for arg in "$@"; do
    if [[ $arg == --proton ]]; then
        proton=true
    else
        args+=("$arg")
    fi
done
if ! "$proton"; then
    cd build
    exec ./sa2-client "${args[@]}"
fi
steam=${STEAM_COMPAT_CLIENT_INSTALL_PATH:-"$HOME/.local/share/Steam"}
for dir in "${PROTON_DIR:-}" "$steam/compatibilitytools.d/Proton-GE Latest" \
           "$steam/steamapps/common/Proton 10.0" "$steam/steamapps/common/Proton - Experimental"; do
    if [[ -n $dir && -x $dir/proton ]]; then
        export STEAM_COMPAT_CLIENT_INSTALL_PATH="$steam" SteamAppId=0
        export STEAM_COMPAT_DATA_PATH="${STEAM_COMPAT_DATA_PATH:-$PWD/work/proton-client}"
        mkdir -p "$STEAM_COMPAT_DATA_PATH"
        proton_path=$(realpath "$dir/proton")
        cd build
        exec "$proton_path" run "$PWD/sa2-client.exe" "${args[@]}"
    fi
done
echo 'Set PROTON_DIR to the directory containing the proton executable.' >&2
exit 1
