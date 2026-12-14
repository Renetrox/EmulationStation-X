# Library and scraping

[Home](Home.md) · [Español](Biblioteca-y-scraper.md)

## ROMs and metadata
Use your configured RetroPie ROM directories. ES-X reads standard `gamelist.xml` metadata (title, description, artwork, video, genre and play statistics) and additional media fields supported by its engine. Back up gamelists before bulk edits. Use the native metadata editor to select media; A chooses/enters, B cancels, Y goes to the parent folder, X clears the media field.

## Scraping
Use the native Scraper or the Skyscraper menu. Configure the provider and scrape selected systems. Skyscraper resource gathering and gamelist generation are separate stages. Native J2ME scraping supports MIDlet-Name from JAR manifests and filename fallback. Provider coverage varies by game.

## TheGamesDB
If the shared key is rate-limited, a user-owned authorized API key may be supplied via the launcher environment variable `ESX_THEGAMESDB_APIKEY`. Do not publish keys. HTTP 429 pauses new requests to that service for about two minutes; it does not reset a quota.

[README details](https://github.com/Renetrox/EmulationStation-X/blob/main/README.md) · [Legacy gamelist format reference](https://github.com/Renetrox/EmulationStation-X/blob/main/GAMELISTS.md) (older Unicode/rendering statements are historical, not current limitations).
