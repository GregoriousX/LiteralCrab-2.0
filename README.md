# LiteralCrab 2.0

An ASI mod for **Disney Infinity 2.0 Gold Edition on Windows**, bringing display fixes, smoother frame pacing, mod support and optional gameplay features to the PC release.

Built on the work of [CrabeLoader](https://github.com/LucasLhomme/CrabeLoader) and [LiteralCrab for Disney Infinity 1.0](https://github.com/GregoriousX/LiteralCrab).

## Features

### Display and performance

- Borderless, windowed and exclusive fullscreen modes, with Alt+Enter switching between borderless and windowed.
- Additional resolutions, including 4K and ultrawide modes supported by your display driver.
- Corrected field of view, a centered 16:9 HUD and menus, and mouse scaling for different window and render sizes.
- Configurable FPS limit from 15 to 1000 FPS, or uncapped output, with adjustable VSync.
- Frame pacing improvements and reduced background overhead.
- Better Alt+Tab behavior and support for Windows screenshot shortcuts in managed window modes.
- Configurable brightness and camera return delay.

### Characters and Toy Boxes

- **Characters in any playset:** select characters from other worlds through My Collection, with their tools, projectiles and visual effects loaded for the destination playset.
- **Toy Box Share:** browse local Toy Box packages from the Toy Box submenu, without a Disney account. Optional server downloads are also supported.
- **DI1 Toy Box imports:** compatible older packages use DI2's native save migration. Individual worlds and toys may behave differently.
- **Higher Toy Box limits:** optionally increase the editor's meter thresholds.
- **Skill unlock key:** optionally choose a key that gives the current character level 20 and every skill.
- Skip startup logos and swap the X/Y buttons of Xbox-compatible controllers.

Gameplay options are off by default. Character freedom is still in development: civilian hit reactions across playsets remain under investigation, and not every character ability has been tested. Server downloads and imported-world gameplay are experimental.

### Mods

- Add playable characters of your own to My Collection, made from a character the game already has or from your own model. New: a first character works in the game, but many details are untested.
- Replace or patch Lua scripts using the same manifest conventions as LiteralCrab for DI1.
- Load loose replacement assets or ordinary ZIP packages.
- Install mods without rebuilding the game's archives.

DI1 mods may need changes for DI2's scripts and assets. See the [modding guide](docs/modding.md).

## Installation

1. Copy `LiteralCrab.asi` and `LiteralCrab.ini` next to `DisneyInfinity2.exe`.
2. Install a compatible **32-bit ASI loader** if you do not already have one. [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader), installed as `dinput8.dll`, is the tested option.
3. Start the game.

Keep the original `binkw32.dll` and game archives unchanged. Avoid running multiple display mods that alter the same settings. When updating, keep a copy of your INI to preserve your preferences.

## Configuration

Edit `LiteralCrab.ini` while the game is closed. Changes apply at the next start. The default display setup is borderless at a 120 FPS cap, with resolution, field-of-view and UI corrections enabled.

```ini
[Display]
Mode=borderless
FrameLimit=120
VSync=auto
```

Optional gameplay features can be enabled separately:

```ini
[Mods]
Enabled=1

[Gameplay]
CharactersInAnyPlayset=1

[ToyBoxes]
Enabled=1

[ToyBox]
LimitScale=2
```

`[Gameplay] UnlockSkillsKey=F5` sets a key that makes the character you are playing level 20 and unlocks its whole skill tree. Use `F1` to `F12`, a letter or a digit from 1 to 9. The default is `off`. The game saves the result at once and there is no undo, so back up your saves first. Skill resets stay available.

Character freedom requires `[Mods] Enabled=1`. Toy Box Share and limit scaling work independently of folder mod loading. A larger Toy Box can use more memory and reduce performance.

| Guide | What it covers |
| --- | --- |
| [Graphics settings](docs/graphics-settings.md) | Window modes, resolution, ultrawide, FPS, VSync, brightness and the game's video options. |
| [Draw distance research](docs/draw-distance.md) | What limits visible distance and the `ShowWholeCity`, `PropDistance`, `ParkedCarDistance` and `DetailDistance` options. |
| [Character freedom](docs/character-freedom.md) | Cross-playset characters, configuration and current limitations. |
| [Toy Box Share](docs/toyboxes.md) | Local packages, DI1 imports and optional servers. |
| [Toy Box limits](docs/toybox-limits.md) | Editor threshold scaling. |
| [Modding](docs/modding.md) | Installing and creating script and asset mods. |
| [Custom characters](docs/custom-characters.md) | Adding your own playable characters: settings, tools, skills, pictures and models. |

## Compatibility and troubleshooting

This mod targets the verified **Windows Gold Edition** executable. It checks compatibility before applying patches and logs unsupported features in `LiteralCrab.log`, beside the ASI.

If something fails, check that log first. For display or FPS problems, enable `[Display] Diagnostics=1`, reproduce the issue and keep the log before the next launch replaces it. Leave diagnostics off for normal play.

The FPS limit controls rendering; it does not speed up the game's simulation. Toy Box Share does not restore Disney's account services or multiplayer servers.

## Build from source

Requires Visual Studio 2022 with C++ tools, the Windows SDK and CMake 3.21 or newer.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32
cmake --build build --config Release --parallel 1 -- /nr:false
ctest --test-dir build -C Release --output-on-failure
```

Output: `build/Release/LiteralCrab.asi`. The default INI is copied beside it. Tests do not launch the game. Set `DI2_EXE` to your installed `DisneyInfinity2.exe` to include executable and particle-library checks; proprietary game files are not included in this repository.

## Credits

- **[Lucas Lhomme (@LucasLhomme)](https://github.com/LucasLhomme)** — creator of **[CrabeLoader](https://github.com/LucasLhomme/CrabeLoader)**, whose display and windowing work forms the foundation of this mod.
- **[GregoriousX](https://github.com/GregoriousX)** — LiteralCrab and the Disney Infinity 2.0 port.
- **[Philip Parkinson II (@philparkinson1204)](https://github.com/philparkinson1204)** — [InfinityUnlocked](https://github.com/philparkinson1204/InfinityUnlocked) and research into playset character restrictions.
- **Tsuda Kageyu** — [MinHook](https://github.com/TsudaKageyu/minhook).
- **Vyacheslav Patkov** — Hacker Disassembler Engine.
- **Mark Adler** — zlib puff decompressor. **Lua.org / PUC-Rio** — Lua 5.1.5, used by the tests.

## License

[GNU GPL v3](LICENSE). See [NOTICE.txt](NOTICE.txt) for upstream attribution and third-party licenses.
