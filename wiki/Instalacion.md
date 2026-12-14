# Instalación y actualización

[Inicio](Inicio.md) · [English](Installation.md)

## Recomendado: módulo RetroPie
Instala sobre RetroPie existente. Respalda primero la configuración real de EmulationStation, incluyendo los destinos de enlaces simbólicos. El módulo sustituye el ejecutable activo, no elimina el script del módulo original. Instala idiomas, vistas previas de temas, integración Skyscraper y carpetas musicales; conserva el tema elegido cuando es posible.

```bash
mkdir -p "$HOME/RetroPie-Setup/scriptmodules/supplementary"
cd "$HOME/RetroPie-Setup/scriptmodules/supplementary"
wget -O emulationstation-es-x.sh https://raw.githubusercontent.com/Renetrox/EmulationStation-X-Module-for-retropie/main/emulationstation-es-x.sh
chmod +x emulationstation-es-x.sh
cd "$HOME/RetroPie-Setup"
sudo ./retropie_setup.sh
```

Elige **Manage packages → Experimental packages → emulationstation-es-x → Install from source**. Reinicia EmulationStation. Para actualizar utiliza **Update from source** o reinstala desde código fuente. Al eliminar ES-X también se elimina el ejecutable activo; reinstala el paquete original emulationstation para regresar a la versión estándar.

## Avanzado: compilación manual
```bash
git clone --recursive https://github.com/Renetrox/EmulationStation-X.git
cd EmulationStation-X
cmake -S . -B build
cmake --build build -j2
```

Instala antes las dependencias de tu plataforma; consulta el módulo y el [flujo de compilación](https://github.com/Renetrox/EmulationStation-X/blob/main/.github/workflows/ccpp.yml). Si faltan submódulos, ejecuta `git submodule update --init --recursive`. Actualiza usando la misma carpeta de compilación. Compilar manualmente no instala automáticamente la integración RetroPie; la configuración gráfica de ARM/GLES y escritorio puede diferir.

[Instrucciones del módulo](https://github.com/Renetrox/EmulationStation-X-Module-for-retropie)
