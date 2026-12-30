#!/usr/bin/env bash
# Static, client-only solver. Build both releases from the same pinned source.
set -euo pipefail
cd "$(dirname "$0")/../.."
mkdir -p work
out=${1:?Specify a build directory}
compiler=${2:-g++}
archive=bullet_3.24+dfsg.orig.tar.xz
if [[ ! -f work/$archive ]]; then
    tmp=$(mktemp work/bullet.XXXXXXXX)
    trap 'rm -f "$tmp"' EXIT
    curl --fail --location --retry 3 --output "$tmp" "https://deb.debian.org/debian/pool/main/b/bullet/$archive"
    mv "$tmp" "work/$archive"
fi
echo "43c1edae2024ba18bb5d7bfd3bb2394b066a79151a29789504a2d8efcdc333d7  work/$archive" | sha256sum -c -
mkdir -p "$out/source"
tar -xJf "work/$archive" --strip-components=1 -C "$out/source"
options=()
if [[ $compiler = *mingw* ]]; then
    options=(-DCMAKE_SYSTEM_NAME=Windows -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY)
    export PATH="$(dirname "$(command -v "$compiler")"):$PATH"
fi
cmake -S tools/physics -B "$out" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER="$compiler" "${options[@]}"
cmake --build "$out" --parallel "${PHYSICS_JOBS:-4}"
touch "$out/ready"
