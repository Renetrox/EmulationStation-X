# Texture performance experiment — stage 1

Scope: preserve existing GL/GLES renderers, FreeImage, PlutoSVG, theme layout,
OptimizeImageVRAM, and RetroPie integration. This stage does not turn on
fully asynchronous first-time image loading or add a GLES3 renderer.

## Changes

- Decode/resize with the existing FreeImage pipeline, then convert scanlines
  directly into the returned RGBA vector. Avoid the intermediate complete
  pixel buffer and a second full-buffer copy. Share the implementation between
  both public ImageIO entry points and preserve bottom-up scanline order.
- Keep resource handles exception-safe and reject failed 32-bit conversions.
- Wait for queued work or exit using a condition-variable predicate, protect
  shutdown with the queue mutex, remove queued requests for deleted resources,
  and skip already loaded requests.
- Texture statistics and queued-byte estimates use dimensions already known.
  They do not decode textures to discover their dimensions. Unknown or
  currently locked dimensions are counted as zero until available; estimates
  can therefore temporarily undercount.

The existing blocking first load and render-thread GL upload are unchanged.
No changes are made to the renderer, SVG rendering, media selection, theme
properties or emulator launching.

## Checks

On a host with g++ and FreeImage development headers/libraries:

```bash
tests/run_texture_performance_tests.sh
python3 tests/test_codebase_hygiene.py
```

The first executable exercises actual FreeImage with generated PNG, JPEG and
BMP images, alpha, odd-width scanlines, resize/cover and invalid data.
The second links the production TextureLoader against a lightweight
TextureData test double (not a GL or real decoder test).

For the development comparison we compiled baseline ImageIO.cpp with its
class renamed to BaselineImageIO and built the image test with
`-DESX_COMPARE_BASELINE`. All tested results matched baseline byte-for-byte.
Three local runs of 40 in-memory 1920x1080 BMP decodes measured
806→699 ms, 687→565 ms, and 686→562 ms (about 13–18% lower time).
These are isolated x86-64 host results; they do not predict frontend FPS,
hardware-specific gains, or results for other formats.

The modified texture source passed C++ syntax checking with the pinned PlutoSVG
and PlutoVG headers. Image/queue tests passed ASan+UBSan with leak detection
disabled (LeakSanitizer is unsupported in this sandbox). A full frontend build,
physical display tests and real-world RAM/VRAM/FPS measurements remain pending.

## Suggested device A/B test

Use identical theme, library, MaxVRAM, resolution, and video settings for
the baseline and experimental branch:

- start and exit repeatedly;
- rapidly change systems and scroll a long game list;
- switch between grid, carousel and detailed views where supported;
- check PNG/JPEG/WebP art, transparent logos, SVG icons and video snapshots;
- compare startup time, process RSS, FPS overlay and perceived stalls;
- exit to shell and restart; check that no texture jobs remain stuck.

Keep GLES1/GLES2/GL desktop fallback and do not change main until validated.
