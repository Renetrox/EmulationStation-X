# Installation and updates

[Home](Home.md) · [Español](Instalacion.md)

## Recommended: RetroPie module
Install on an existing RetroPie system. Back up your actual EmulationStation configuration and linked configuration targets first. The module replaces the active frontend executable, not the original module script. It installs languages, theme previews, Skyscraper integration and music directories; it preserves the selected theme where possible.

```bash
mkdir -p "$HOME/RetroPie-Setup/scriptmodules/supplementary"
cd "$HOME/RetroPie-Setup/scriptmodules/supplementary"
wget -O emulationstation-es-x.sh https://raw.githubusercontent.com/Renetrox/EmulationStation-X-Module-for-retropie/main/emulationstation-es-x.sh
chmod +x emulationstation-es-x.sh
cd "$HOME/RetroPie-Setup"
sudo ./retropie_setup.sh
```

Choose **Manage packages → Experimental packages → emulationstation-es-x → Install from source**. Restart EmulationStation. To update, use **Update from source** or reinstall from source. Removing ES-X removes the active frontend executable; reinstall the original emulationstation package to return to stock.

## Advanced: manual compilation
```bash
git clone --recursive https://github.com/Renetrox/EmulationStation-X.git
cd EmulationStation-X
cmake -S . -B build
cmake --build build -j2
```

Install platform-appropriate dependencies first; see the module and [build workflow](https://github.com/Renetrox/EmulationStation-X/blob/main/.github/workflows/ccpp.yml). If submodules are missing, run `git submodule update --init --recursive`. Use the same build directory when updating. A manual build does not install the RetroPie integration automatically. ARM/GLES and desktop graphics configuration may differ.

[Module instructions](https://github.com/Renetrox/EmulationStation-X-Module-for-retropie)
