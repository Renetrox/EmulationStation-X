# Biblioteca y scraper

[Inicio](Inicio.md) · [English](Library-and-Scraping.md)

## ROMs y metadatos
Utiliza las carpetas ROM configuradas en RetroPie. ES-X lee metadatos estándar de `gamelist.xml` (título, descripción, arte, vídeo, género y estadísticas) y campos multimedia adicionales del motor. Respalda las listas antes de editarlas masivamente. En el selector multimedia del editor nativo, A selecciona o entra, B cancela, Y sube de carpeta y X limpia el campo.

## Scraper
Usa el Scraper nativo o el menú Skyscraper. Configura el proveedor y procesa los sistemas elegidos. La recopilación de recursos y generación de gamelist con Skyscraper son pasos distintos. El scraper J2ME admite MIDlet-Name de manifiestos JAR y alternativa por nombre de archivo. La cobertura depende del proveedor y juego.

## TheGamesDB
Si la clave compartida alcanza límites, puedes usar una clave propia autorizada mediante la variable de entorno `ESX_THEGAMESDB_APIKEY` del lanzador. No publiques claves. HTTP 429 pausa las nuevas solicitudes a ese servicio durante unos dos minutos; no restablece la cuota.

[Detalles del README](https://github.com/Renetrox/EmulationStation-X/blob/main/README.md) · [Referencia histórica del formato gamelist](https://github.com/Renetrox/EmulationStation-X/blob/main/GAMELISTS.md) (las afirmaciones antiguas sobre Unicode/renderizado no son limitaciones actuales).
