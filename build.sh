#!/bin/sh
set -eu
cd "$(dirname "$0")"

version=$(tools/version.sh)

case "${1:-ppc}" in
    host)
        cmake -S . -B build/host -G Ninja
        cmake --build build/host
        ./build/host/test_themehospi9
        ;;
    ppc)
        . toolchain/find.sh
        tc=$RETRO68/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
        cmake -S . -B build/ppc -G Ninja -DCMAKE_TOOLCHAIN_FILE="$tc"
        cmake --build build/ppc
        mkdir -p build/ppc/dist
        cp build/ppc/ThemeHospi9.bin "build/ppc/dist/ThemeHospi9-$version.app.bin"
        python3 tools/binhex.py "build/ppc/dist/ThemeHospi9-$version.app.bin" "build/ppc/dist/ThemeHospi9-$version.hqx"
        python3 tools/binhex.py --compare "build/ppc/dist/ThemeHospi9-$version.hqx" "build/ppc/dist/ThemeHospi9-$version.app.bin"
        echo "Built build/ppc/dist/ThemeHospi9-$version.app.bin and .hqx"
        ;;
    *)
        echo "usage: $0 [host|ppc]" >&2
        exit 2
        ;;
esac
