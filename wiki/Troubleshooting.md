# Troubleshooting

[Home](Home.md) · [Español](Solucion-de-problemas.md)

| Symptom | First check |
|---|---|
| CMake cannot load cache | Configure first: `cmake -S . -B build`, then `cmake --build build -j2`. Use your actual build directory. |
| Games/systems missing | Check mount, ROM path, extensions in es_systems.cfg and filters; verify files are readable by the frontend user. |
| Game fails to launch | Test the same emulator via RetroPie; inspect Runcommand log (commonly /dev/shm/runcommand.log). |
| Theme slow or blank | Switch to a known light theme; verify asset paths, supported XML and graphics drivers. |
| Search returns no matches | Check loaded systems, title/filename, existing filters and hidden/kid rules. |
| Scraper limited | Check network, provider status and authorized credentials; avoid repeated requests during HTTP 429. |
| Port compatibility unverified | Refresh X-TRAS; compare with installed RetroPie-Setup. |

Check `~/.emulationstation/es_log.txt` if available. Include ES-X commit, device, OS, display backend, theme, reproduction steps and relevant sanitized logs when [reporting a bug](https://github.com/Renetrox/EmulationStation-X/issues). Never publish API keys or passwords.
