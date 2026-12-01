# Physical volume keys without a desktop

On Linux direct SDL video backends (for example `kmsdrm`), ES-X handles
volume-up/down and mute globally before normal input mapping. Volume steps are
5 percentage points; holding up/down repeats. Mute stores the current level,
sets the mixer to zero and restores the stored level on the next press.
Repeated mute events do not toggle it repeatedly. Both keycodes and scancodes
are accepted. No controller buttons or ordinary +/- keys are reassigned.

X11 and Wayland retain desktop ownership of media keys. The existing ALSA
volume monitor continues showing changes made outside ES-X. Unknown/null,
dummy and offscreen SDL drivers do not enable direct handling.

The configured `AudioCard` and `AudioDevice` must expose an ALSA playback
volume control. ES-X does not select another sound card automatically. Controls
with a fixed volume range are unavailable. Writes apply to every supported
playback channel, including mono mixers.
Playback mute switches are read and updated when the control provides them.
Volume-key presses wake the frontend and dismiss its screensaver without
passing the key to the current menu.

## TTY smoke test

1. Build this branch with the usual ES-X build commands and launch the resulting
   binary from a real TTY without starting X11 or Wayland.
2. In Sound Settings, verify that System Volume changes the audible volume.
   If it does not, fix Audio Card/Audio Device first.
3. Exit the menu and press volume-up/down. Check the audible volume and bar.
4. Hold each key, check the 0/100 limits, and press mute twice to check restore.
5. Confirm volume keys do not navigate menus or get captured by input setup.
6. Run the same binary in the desktop and verify one physical press still causes
   one volume change.

The log includes `Volume keys: SDL driver=...` and `direct handling=1` on direct
backends. A handled adjustment logs `Volume key: requested=...%, actual=...%`.
An unusable mixer logs `Volume key received, but the configured ALSA mixer is
unavailable`. If direct handling is enabled but pressing a key produces neither
message, inspect the SDL/input-device path (permissions, device classification,
SDL build). This implementation does not add a second raw evdev reader.

The frontend handler does not remain active while an external emulator runs.

## Handler regression test

With SDL2 development headers installed, no SDL runtime/linking is needed:

```sh
c++ -std=c++11 -Wall -Wextra -pedantic $(pkg-config --cflags sdl2) \
  -Ies-app/src tests/test_volume_keys.cpp -o /tmp/esx-volume-keys-test
/tmp/esx-volume-keys-test
```

This test checks event routing and volume requests, not physical input, ALSA,
rendering or a complete ES-X build. Those require the smoke test above.
