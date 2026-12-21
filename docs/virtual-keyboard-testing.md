# Virtual keyboard experiment

Branch: `test/virtual-keyboard-enhancements`

## Controller

- D-pad / stick: move among keys; hold to repeat. Left/right wrap within the row.
- A: activate the highlighted key.
- B or ✖: close; when edited, confirm whether to keep changes.
- X: backspace (hold for repeated deletion).
- Y: insert space.
- L1 / R1: move the text cursor (hold to repeat). Legacy pageup/pagedown mappings are supported.
- Start or ✓: apply.
- ⇧: toggle case; áé: switch to the extended accent/symbol layer; ↵: insert a newline in a multiline field.
- CLR: clear the text locally; apply separately.

Physical keyboard: type normally, Left/Right/Home/End move the caret, Backspace and Delete remove before/after the caret, Escape requests close. Enter applies in single-line fields, inserts a newline in descriptions, Ctrl+Enter applies a multiline edit.

## Tests

```sh
g++ -std=c++11 -Wall -Wextra -pedantic tests/test_virtual_keyboard.cpp -o /tmp/esx-keyboard-test
/tmp/esx-keyboard-test
```

Manual validation (PC and Orange Pi 4A):
1. Open global search; type a name with both virtual and physical keyboards, including accented letters / ñ / Guarani.
2. Hold D-pad Left/Right and X, release; verify movement/deletion stops. Move using L1/R1 and edit in the middle of an existing word.
3. Verify ✓ spans the three intended rows; navigate to/from wide bottom keys and ensure focus remains visible.
4. Open metadata description and enter multiple lines; verify scrolling, newline key and Start. Check that the title field remains single-line.
5. Change text, press B or ✖; test both save and discard. Search again, and create a custom collection. Confirm no other GUI is accidentally closed.
6. Test both dark and light menus, English/Spanish and another language; check help prompts and glyph rendering at 4:3 and 16:9.
7. Disconnect a USB controller while repeating, then reconnect and verify normal input.
