# Development and project history

[Home](Home.md) · [Español](Desarrollo.md)

## Architecture
The C++ frontend is split into `es-core` (components, renderer, input, theme parsing and window) and `es-app` (systems, metadata, collections, views, scrapers and RetroPie integration). The RetroPie module handles installation. Search uses loaded real systems and the normal launch path; it does not require a service or external database.

## Contributing
Use a focused test branch; keep classic-theme defaults unchanged and new visual behavior opt-in. Include a regression test where practical. Verify builds on target hardware, controller navigation, return from emulators and missing assets. Report the exact commit and test environment; distinguish unit tests from complete runtime validation.

- [Source tree](https://github.com/Renetrox/EmulationStation-X/tree/main)
- [Search test](https://github.com/Renetrox/EmulationStation-X/blob/main/tests/test_global_game_search.cpp)
- [Legacy development notes](https://github.com/Renetrox/EmulationStation-X/blob/main/DEVNOTES.md)

## Project history
ES-X began as an extension to create more expressive themes without leaving RetroPie. It grew to include runtime language files, configurable layouts, multimedia, X-TRAS, background tasks and native global search. The search entered main on December 14, 2026 ([commit 0a69f30](https://github.com/Renetrox/EmulationStation-X/commit/0a69f308a9a5b720bf4b94b16092d678b45cb61c)). See the commit history for precise evolution. Original EmulationStation and third-party contributions are acknowledged in [CREDITS.md](https://github.com/Renetrox/EmulationStation-X/blob/main/CREDITS.md); the project uses the [MIT license](https://github.com/Renetrox/EmulationStation-X/blob/main/LICENSE.md).
