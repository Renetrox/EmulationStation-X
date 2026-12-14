# Global game search (experimental)
- Press Y on the system screen unless the grid uses Y for INFO. Alternatively open MAIN MENU > SEARCH GAMES.
- Search with the existing virtual keyboard. Blank/cancel leaves the current view intact.
- Results list the title and original system, with 40 entries per page and filenames for same-title matches in the same system. A launches directly through the normal ViewController path and restores the results/page/selection after the return animation. X opens the original themed gamelist focused on the game. Y opens a new query (cancel preserves results), L1/R1 switch pages, and B closes the results.
- Searches loaded real systems, not collections. No dependency on enabling All Games, no network, no gamelist edits. Existing system filters and hidden/kid eligibility are respected.
- Matching is ASCII case-insensitive, with exact/prefix/substring/word matches and filename fallback. UTF-8 is preserved but not accent/case normalized.
- Verify on x86 and ARM: empty query, no results, multiple systems, hidden/kid games, folders, grid info Y, many results, return from results, game launch and theme switching.
- Unit test covers the matcher only; full build and device UI test are separate.

- Test direct launch from system view and main menu under instant, fade and slide transitions, then B; verify audio and playcount/lastplayed, X navigation, repeated Y/cancel and L1/R1 page boundaries.
