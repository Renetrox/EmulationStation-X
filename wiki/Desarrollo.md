# Desarrollo e historia del proyecto

[Inicio](Inicio.md) · [English](Development.md)

## Arquitectura
El frontend C++ se divide en `es-core` (componentes, renderizado, entrada, temas y ventana) y `es-app` (sistemas, metadatos, colecciones, vistas, scraper e integración RetroPie). El módulo RetroPie gestiona la instalación. La búsqueda consulta sistemas reales cargados y usa el lanzamiento normal; no necesita un servicio ni base de datos externa.

## Contribuir
Usa una rama experimental específica; conserva los valores clásicos y deja los nuevos efectos visuales como opciones. Incluye pruebas de regresión cuando sea posible. Verifica compilación en el equipo objetivo, controles, retorno de emuladores y recursos faltantes. Indica commit y entorno; distingue pruebas unitarias de validación completa.

- [Código fuente](https://github.com/Renetrox/EmulationStation-X/tree/main)
- [Prueba del buscador](https://github.com/Renetrox/EmulationStation-X/blob/main/tests/test_global_game_search.cpp)
- [Notas históricas de desarrollo](https://github.com/Renetrox/EmulationStation-X/blob/main/DEVNOTES.md)

## Historia del proyecto
ES-X nació como una extensión para crear temas más expresivos sin abandonar RetroPie. Evolucionó incorporando idiomas en tiempo de ejecución, diseños configurables, multimedia, X-TRAS, tareas en segundo plano y búsqueda global nativa. La búsqueda llegó a main el 14 de diciembre de 2026 ([commit 0a69f30](https://github.com/Renetrox/EmulationStation-X/commit/0a69f308a9a5b720bf4b94b16092d678b45cb61c)). Consulta el historial de commits para la evolución precisa. Se reconoce a EmulationStation original y colaboradores externos en [CREDITS.md](https://github.com/Renetrox/EmulationStation-X/blob/main/CREDITS.md); el proyecto utiliza la [licencia MIT](https://github.com/Renetrox/EmulationStation-X/blob/main/LICENSE.md).
