#!/usr/bin/env bash
# Cross-link the native client with the official x64 Windows libcurl build.
# Both the release and the developer build use the same TLS library and roots.
set -euo pipefail
mkdir -p work
stage=$(mktemp -d "$PWD/work/windows-tls.XXXXXXXX")
trap 'rm -rf "$stage"' EXIT
fetch() {
    local url=$1 sha=$2 file=${1##*/}
    if [[ ! -f work/$file ]]; then
        curl --fail --location --retry 3 --output "$stage/$file" "$url"
        echo "$sha  $stage/$file" | sha256sum -c -
        mv "$stage/$file" "work/$file"
    fi
    echo "$sha  work/$file" | sha256sum -c -
}
version=8.24.0_5
sdk=curl-$version-win64-mingw
roots=cacert-2026-12-03.pem
fetch "https://curl.se/windows/dl-$version/$sdk.zip" \
    601c5d07538d7dfe3350f4c73c6ed6a49b21a6cf2c8d072fb609fb1cb8340042
fetch "https://curl.se/ca/$roots" \
    e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12
unzip -q "work/$sdk.zip" -d "$stage"
lib="$stage/$sdk"
# Keep the roots inside the executable so that a partial update cannot lose them.
{
    echo 'static char caBundle[] = R"SA2PEM('
    cat "work/$roots"
    echo ')SA2PEM";'
} > "$stage/windows_roots.hpp"
if [[ -n ${TLS_NOTICES:-} ]]; then
    {
        echo "https://curl.se/windows/dl-$version/$sdk.zip"
        cat "$lib/COPYING.txt"
        for file in "$lib"/dep/*/{COPYING.txt,LICENSE.*}; do
            echo
            echo "${file#"$lib/"}"
            cat "$file"
        done
        echo
        echo "Mozilla root certificates (MPL 2.0) https://curl.se/ca/$roots"
        echo "https://mozilla.org/MPL/2.0/"
    } > "$TLS_NOTICES"
fi
"${WIN_CXX:-x86_64-w64-mingw32-g++}" -DCURL_STATICLIB -I"$stage" -I"$lib/include" "$@" \
    -L"$lib/lib" -Wl,--start-group "$lib/lib/libcurl.a" -lbrotlidec -lbrotlicommon -lnghttp2 -lnghttp3 \
    -lngtcp2 -lngtcp2_crypto_libressl -lssh2 -lssl -lcrypto -lpsl -lz -lzstd -Wl,--end-group \
    -lws2_32 -lcrypt32 -lbcrypt -lsecur32 -lwldap32 -liphlpapi -lnormaliz -ladvapi32 -lucrt
