# Solución de problemas

[Inicio](Inicio.md) · [English](Troubleshooting.md)

| Síntoma | Primera comprobación |
|---|---|
| CMake no encuentra cache | Configura: `cmake -S . -B build`, luego `cmake --build build -j2`. Usa tu carpeta real de compilación. |
| No aparecen juegos/sistemas | Comprueba montaje, rutas ROM, extensiones en es_systems.cfg y filtros; verifica lectura por el usuario del frontend. |
| No inicia un juego | Prueba el mismo emulador vía RetroPie; revisa el registro Runcommand (habitualmente /dev/shm/runcommand.log). |
| Tema lento o en blanco | Cambia a un tema ligero conocido; verifica recursos, XML admitido y controladores gráficos. |
| Búsqueda sin resultados | Comprueba sistemas cargados, título/archivo, filtros y restricciones de ocultos/infantiles. |
| Scraper limitado | Comprueba conexión, proveedor y credenciales autorizadas; evita repetir solicitudes durante HTTP 429. |
| Compatibilidad de port sin verificar | Actualiza X-TRAS; compara con RetroPie-Setup instalado. |

Consulta `~/.emulationstation/es_log.txt` si existe. Al [reportar un fallo](https://github.com/Renetrox/EmulationStation-X/issues), indica commit de ES-X, equipo, SO, backend gráfico, tema, pasos para reproducir y registros pertinentes sin datos privados. Nunca publiques claves ni contraseñas.
