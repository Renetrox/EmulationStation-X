#!/usr/bin/env bash
# Standalone checks; requires a C++ compiler and FreeImage development library.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
CXX="${CXX:-g++}"
# Allow a distribution-specific FreeImage include/library path.
read -r -a fi_cflags <<< "${FREEIMAGE_CFLAGS:-}"
read -r -a fi_libs <<< "${FREEIMAGE_LIBS:--lfreeimage}"
"$CXX" -std=c++11 -O2 -Ies-core/src "${fi_cflags[@]}" \
    tests/test_imageio_pixels.cpp es-core/src/ImageIO.cpp "${fi_libs[@]}" -o "$tmp/imageio"
"$tmp/imageio"
"$CXX" -std=c++11 -O2 -pthread -ffunction-sections -fdata-sections \
    -Ies-core/src tests/test_texture_loader.cpp es-core/src/resources/TextureDataManager.cpp \
    -Wl,--gc-sections -o "$tmp/texture-loader"
timeout 20 "$tmp/texture-loader"
