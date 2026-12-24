#!/usr/bin/env bash
# Linux/SDL2/Mesa test; GNU ld wrappers forward to real GL functions.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
CXX="${CXX:-g++}"
read -r -a sdl_flags <<< "${SDL_CFLAGS:-$(pkg-config --cflags sdl2)}"
read -r -a sdl_libs <<< "${SDL_LIBS:-$(pkg-config --libs sdl2)}"
read -r -a gl_libs <<< "${GL_LIBS:--lGL}"
read -r -a gles_libs <<< "${GLES_LIBS:--lGLESv2}"
common=( -std=c++11 -O2 -ffunction-sections -fdata-sections -Ies-core/src "${sdl_flags[@]}"
    tests/test_renderer_state_cache.cpp es-core/src/math/*.cpp
    -Wl,--gc-sections,--wrap=SDL_GL_CreateContext,--wrap=glBindTexture,--wrap=glBlendFunc,--wrap=glDrawArrays )
"$CXX" "${common[@]}" -DUSE_OPENGL_21 es-core/src/renderers/Renderer_GL21.cpp \
    -Wl,--wrap=glLoadMatrixf "${sdl_libs[@]}" "${gl_libs[@]}" -o "$tmp/gl21"
"$CXX" "${common[@]}" -DUSE_OPENGLES_20 es-core/src/renderers/Renderer_GLES20.cpp \
    -Wl,--wrap=glUniformMatrix4fv,--wrap=glVertexAttribPointer,--wrap=glBufferData \
    "${sdl_libs[@]}" "${gles_libs[@]}" -o "$tmp/gles20"
# On the test host choose the offscreen driver; users can select an X11 driver.
SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-offscreen}" timeout 30 "$tmp/gl21"
SDL_VIDEODRIVER="${SDL_VIDEODRIVER:-offscreen}" timeout 30 "$tmp/gles20"
