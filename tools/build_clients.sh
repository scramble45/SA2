#!/usr/bin/env bash
# Build standalone client downloads from source without reading private build/ files.
set -euo pipefail
cd "$(dirname "$0")/.."
root=$PWD
# Use commit time for the PE header and both archives so a release rerun
# can compare bytes with the existing downloads.
SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-$(git log -1 --format=%ct 2>/dev/null || date +%s)}
export SOURCE_DATE_EPOCH TZ=UTC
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
# The curl SDK and its LibreSSL objects require the UCRT MinGW ABI. Use the
# same verified toolchain on developer machines and the Ubuntu release runner.
toolchain=llvm-mingw-20261215-ucrt-ubuntu-22.04-x86_64
if [[ ! -f work/$toolchain.tar.xz ]]; then
    curl --fail --location --retry 3 --output "$stage/$toolchain.tar.xz" \
        "https://github.com/mstorsjo/llvm-mingw/releases/download/20261215/$toolchain.tar.xz"
    mv "$stage/$toolchain.tar.xz" "work/$toolchain.tar.xz"
fi
echo "7f4e94c4c3a22644d55d161c15c3c0cb4aae2373a83af87e460bb8c0af7058be  work/$toolchain.tar.xz" | sha256sum -c -
tar -xJf "work/$toolchain.tar.xz" -C "$stage"
export WIN_CXX="$stage/$toolchain/bin/x86_64-w64-mingw32-clang++"
cp "$stage/$toolchain/LICENSE.TXT" "$win/MinGW-NOTICES.txt"

# Link the MinGW C++ and threading runtimes into the exe. Use the official SDL2 DLL.
bash tools/physics/build.sh build/bullet "${CXX:-g++}"
bash tools/physics/build.sh "$stage/bullet-win" "$WIN_CXX"
for platform in "$win" "$linux"; do
    cp build/bullet/source/LICENSE.txt "$platform/Bullet-LICENSE.txt"
done
physics=(-lBulletDynamics -lBulletCollision -lLinearMath)
flags=(-std=c++17 -O2 -Wall -Wextra -Iserver -s)
read -ra sdl_flags <<< "$(sdl2-config --cflags --libs | tr '\n' ' ')"
"${CXX:-g++}" "${flags[@]}" -include tools/linux_glibc.hpp -static-libgcc -static-libstdc++ \
    client/main.cpp -o "$linux/build/sa2-client" "${sdl_flags[@]}" -lGL -lcurl -isystem build/bullet/source/src -Lbuild/bullet "${physics[@]}"
glibc=$(readelf --version-info "$linux/build/sa2-client" | grep -oE 'GLIBC_[0-9.]+' | sort -Vu | tail -1)
echo "Linux client requires $glibc"
if [[ $(printf '%s\n' GLIBC_2.39 "$glibc" | sort -V | tail -1) != GLIBC_2.39 ]]; then
    echo 'Build the client with the Ubuntu 24.04 release toolchain for glibc compatibility.' >&2
    exit 1
fi
TLS_NOTICES="$win/TLS-NOTICES.txt" bash tools/windows_tls.sh "${flags[@]}" -static -mwindows -Dmain=SDL_main \
    -I"$sdl/include/SDL2" client/main.cpp -o "$win/build/sa2-client.exe" \
    -isystem "$stage/bullet-win/source/src" -L"$stage/bullet-win" "${physics[@]}" \
    -lmingw32 "$sdl/lib/libSDL2main.a" "$sdl/lib/libSDL2.dll.a" -lopengl32 -lws2_32 -lwinpthread
"$stage/$toolchain/bin/x86_64-w64-mingw32-objdump" -p "$win/build/sa2-client.exe" > "$stage/imports"
if grep -Ei 'DLL Name: (lib(gcc|stdc|winpthread|curl|ssl|crypto|c\+\+|unwind)|python)' "$stage/imports"; then
    echo 'Unexpected client runtime dependency' >&2
    exit 1
fi

# Always create new archives. Updating an old ZIP in place could keep obsolete files.
tar -C "$linux" --owner=0 --group=0 --mtime="@$SOURCE_DATE_EPOCH" -czf "$stage/SA2-Linux-x86_64.tar.gz" \
    build/sa2-client play.sh master.example.cfg INSTALL.md Bullet-LICENSE.txt
find "$win" -type f -exec touch -d "@$SOURCE_DATE_EPOCH" {} +
(cd "$win" && zip -q -X "$stage/SA2-Windows-x86_64.zip" build/sa2-client.exe build/SDL2.dll \
    play.cmd play.sh master.example.cfg INSTALL.md Bullet-LICENSE.txt SDL2-LICENSE.txt MinGW-NOTICES.txt TLS-NOTICES.txt)
(cd "$stage" && sha256sum SA2-Linux-x86_64.tar.gz SA2-Windows-x86_64.zip > SHA256SUMS)
mv "$stage"/{SA2-Linux-x86_64.tar.gz,SA2-Windows-x86_64.zip,SHA256SUMS} dist/clients/
cat dist/clients/SHA256SUMS
