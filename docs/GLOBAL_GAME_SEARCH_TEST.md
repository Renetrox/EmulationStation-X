# Global game search (experimental)
- Press Y on the system screen unless the grid uses Y for INFO. Alternatively open MAIN MENU > SEARCH GAMES.
- Search with the existing virtual keyboard. Blank/cancel leaves the current view intact.
- Results list the title and original system, with 40 entries per page. A opens the original themed game list focused on the game; B closes the results and returns to the previous screen/menu.
- Searches loaded real systems, not collections. No dependency on enabling All Games, no network, no gamelist edits. Existing system filters and hidden/kid eligibility are respected.
- Matching is ASCII case-insensitive, with exact/prefix/substring/word matches and filename fallback. UTF-8 is preserved but not accent/case normalized.
- Verify on x86 and ARM: empty query, no results, multiple systems, hidden/kid games, folders, grid info Y, many results, return from results, game launch and theme switching.
- Unit test covers the matcher only; full build and device UI test are separate.
