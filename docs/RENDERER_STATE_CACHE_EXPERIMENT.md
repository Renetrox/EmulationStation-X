# Renderer state-cache experiment — stage 2

This branch is based on the validated stage-1 texture experiment
(`test/renderer-performance-optimizations`). It changes only the OpenGL 2.1
and GLES 2.0 renderer backends and leaves the original GL 1.4/GLES 1.0
paths untouched.

## Scope

- Avoid repeated GL texture binds when the same valid texture is already
  bound. Track creation, updates (including restoring the white texture),
  and deletion of the current texture. Reset the cache with each context.
- Avoid repeating identical blend factors.
- Skip uploads of unchanged projection/model matrices; GLES2 also skips
  the redundant MVP matrix multiplication. Keep the existing model
  translation rounding.
- In GLES2, configure the same three vertex attribute pointers once per
  context instead of once per draw. The VBO object is unchanged, even
  though `glBufferData` replaces its contents for every draw.

The cache assumes ownership of the GL context's drawing state by these
backends. There are no direct calls changing this state elsewhere in the
current ES-X source. This stage does not batch or reorder draws, change
buffer upload strategy, shaders, textures, clipping, video, or theme layout.
It does not add GLES3 or require newer graphics APIs.

## A/B comparison and rollback

Cache is enabled by default on these two backends. Run the same binary with
the original per-call state behavior using:

```bash
ESX_DISABLE_RENDER_STATE_CACHE=1 ./emulationstation
```

Use the same theme, library, video and VSync settings for both modes.
The startup log reports whether the cache is enabled. Removing the
environment variable (or setting it to 0) restores the default.
Stage 1 remains an independent branch.

## Automated checks

On Linux with SDL2, GL and GLES2 development packages:

```bash
tests/run_renderer_state_cache_tests.sh
python3 tests/test_codebase_hygiene.py
```

A different SDL video driver can be selected via `SDL_VIDEODRIVER=x11`
when a display is available. The test uses real SDL/GL contexts and linker
wrappers to count driver calls. It compares the full framebuffer bytes
with caching disabled and enabled, then recreates the context and repeats
the scene. It tests texture and glyph updates, deletion, rounded transforms,
projection changes, blend transitions, clipping, lines, and triangle strips.

Mesa llvmpipe 25.0.7 software rendering, with both the default supported
contexts and strict Mesa version overrides of GL 2.1 / GLES 2.0:
the framebuffer was byte-identical across modes and context recreation.

| Driver call | GL21 disabled/enabled | GLES20 disabled/enabled |
|---|---:|---:|
| Texture binds | 25 / 11 | 25 / 11 |
| Blend state | 19 / 3 | 19 / 3 |
| Matrix transfers | 31 / 6 | 31 / 6 |
| Vertex attribute pointers | N/A | 57 / 3 |
| Draw calls | 19 / 19 | 19 / 19 |
| Vertex buffer data uploads | N/A | 19 / 19 |

These counts are for the synthetic scene, not a measurement of ES-X FPS or
speed on actual hardware. The existing SDL offscreen + GL 2.1 version
override leaves GL_INVALID_ENUM at SDL_GL_CreateContext even with the
unmodified renderer; the test reports and drains only that pre-renderer
error, and checks for GL errors afterward. No production SDL behavior was
changed.

Full frontend compilation and validation on the GM45 PC and Orange Pi
4A are still required, especially after returning from a game, with
theme transitions, custom clipping, metadata/video, and dynamic fonts.
