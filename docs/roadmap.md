# Roadmap

The goal is what the [Rogue Squadron 3D decompilation](https://github.com/bkacjios/rs3d) has. Each part is a CMake option that
can be left out, so that the original's behaviour stays available.

| Part | Option | State |
|---|---|---|
| Standalone EXE without the original program | `RE_STANDALONE` | plays |
| No disc needed | `RE_NO_CD` | done |
| Fixes for the original's bugs | `RE_FIXES` | done for the bugs found so far; a random crash in level 18 is left |
| Direct3D 11/12, OpenGL and Vulkan over bgfx | `RE_MODERN_RENDERER` | draws the game on all four; off by default |
| Antialiasing, texture filters, per-pixel lighting | `RE_MODERN_RENDERER` | done |
| Sun shadows, ambient occlusion | `RE_MODERN_RENDERER` | done |
| Graphics page in the options menu | `RE_MODERN_RENDERER` | done |
| SDL3 for settings, joysticks and sound | `RE_SDL` | works, not tested with a real pad. Keyboard, mouse and window stay with Windows |
| Any resolution, window or borderless | `RE_ENHANCEMENTS` | done |
| Wide screen | `RE_ENHANCEMENTS` | done |
| Game speed independent of the frame rate | `RE_ENHANCEMENTS` | done |
| Gamepad layout and rumble | `RE_ENHANCEMENTS`, `RE_SDL` | works with a simulated pad |
| Native Linux | `cmake/i686-linux.cmake` | works: menus and level 2 tested. Sound and pads not tested yet |
| AppImage for the Steam Deck | | open |
| Windows installer | | open |
| Level editor | `RE_EDITOR` | open |
