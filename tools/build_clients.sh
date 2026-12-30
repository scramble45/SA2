#!/usr/bin/env bash
# Build standalone client downloads from source without reading private build/ files.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
mkdir -p dist/clients work
stage=$(mktemp -d "$root/work/client-pack.XXXXXXXX")
trap 'rm -rf "$stage"' EXIT
sdk=SDL2-devel-2.32.10-mingw.tar.gz
if [[ ! -f work/$sdk ]]; then
    curl --fail --location --retry 3 --output "$stage/$sdk" \
        "https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/$sdk"
    mv "$stage/$sdk" "work/$sdk"
fi
echo "83a5d74012311edc3c0d40ea6faecbe57ad692aa033fa5dc273cc937e3938ff2  work/$sdk" | sha256sum -c -
tar -xzf "work/$sdk" -C "$stage" SDL2-2.32.10/{LICENSE.txt,x86_64-w64-mingw32}
sdl="$stage/SDL2-2.32.10/x86_64-w64-mingw32"
win="$stage/windows"
linux="$stage/linux"
for platform in "$win" "$linux"; do
    mkdir -p "$platform/build"
    cp play.sh master.example.cfg "$platform/"
    cp docs/client-install.md "$platform/INSTALL.md"
done
cp play.cmd "$win/"
cp "$sdl/bin/SDL2.dll" "$win/build/"
cp "$stage/SDL2-2.32.10/LICENSE.txt" "$win/SDL2-LICENSE.txt"
if [[ -f /usr/share/doc/mingw-w64-common/copyright ]]; then
    cp /usr/share/doc/mingw-w64-common/copyright "$win/MinGW-NOTICES.txt"
else
    cp /usr/share/licenses/mingw-w64-winpthreads/COPYING.MinGW-w64-runtime.txt "$win/MinGW-NOTICES.txt"
fi

# Link the MinGW C++ and threading runtimes into the exe. Use the official SDL2 DLL.
flags=(-std=c++17 -O2 -Wall -Wextra -Iserver -s -static-libgcc -static-libstdc++)
read -ra sdl_flags <<< "$(sdl2-config --cflags --libs | tr '\n' ' ')"
"${CXX:-g++}" "${flags[@]}" client/main.cpp -o "$linux/build/sa2-client" "${sdl_flags[@]}" -lGL -lcurl
TLS_NOTICES="$win/TLS-NOTICES.txt" bash tools/windows_tls.sh "${flags[@]}" -static -mwindows -Dmain=SDL_main \
    -I"$sdl/include/SDL2" client/main.cpp -o "$win/build/sa2-client.exe" \
    -lmingw32 "$sdl/lib/libSDL2main.a" "$sdl/lib/libSDL2.dll.a" -lopengl32 -lws2_32 -lwinpthread
x86_64-w64-mingw32-objdump -p "$win/build/sa2-client.exe" > "$stage/imports"
if grep -Ei 'DLL Name: (lib(gcc|stdc|winpthread|curl|ssl|crypto)|python)' "$stage/imports"; then
    echo 'Unexpected client runtime dependency' >&2
    exit 1
fi

# Always create new archives. Updating an old ZIP in place could keep obsolete files.
tar -C "$linux" --owner=0 --group=0 -czf "$stage/SA2-Linux-x86_64.tar.gz" \
    build/sa2-client play.sh master.example.cfg INSTALL.md
(cd "$win" && zip -q -X "$stage/SA2-Windows-x86_64.zip" build/sa2-client.exe build/SDL2.dll \
    play.cmd play.sh master.example.cfg INSTALL.md SDL2-LICENSE.txt MinGW-NOTICES.txt TLS-NOTICES.txt)
(cd "$stage" && sha256sum SA2-Linux-x86_64.tar.gz SA2-Windows-x86_64.zip > SHA256SUMS)
mv "$stage"/{SA2-Linux-x86_64.tar.gz,SA2-Windows-x86_64.zip,SHA256SUMS} dist/clients/
cat dist/clients/SHA256SUMS
