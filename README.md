# LiteralCrab for Disney Infinity 2.0

**Windows Gold Edition · 32-bit ASI · v1.0.1**

LiteralCrab adds borderless and ultrawide display options, frame pacing, Lua and asset mods, playable custom characters and local Toy Box sharing to the PC game.

[Releases](https://github.com/GregoriousX/LiteralCrab-2.0/releases) · [Install](#install) · [Settings](docs/configuration.md) · [Troubleshooting](docs/troubleshooting.md) · [Polski](#polski)

## Install

1. Close the game. Check [Releases](https://github.com/GregoriousX/LiteralCrab-2.0/releases) for a package containing `LiteralCrab.asi` and `LiteralCrab.ini`. If only source code is available, [build it](#build-from-source).
2. Put both files beside `DisneyInfinity2.exe`. Keep the original game archives and `binkw32.dll` intact.
3. Use one **32-bit ASI loader**. The tested setup uses [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) as `dinput8.dll`. Check what is installed before replacing any existing DLL.
4. Start the game once. Check the version in the first line of `LiteralCrab.log` and look for `READY: DI2 display hooks installed`. Optional features report their own status separately.

```text
<GAME_DIR>/
  DisneyInfinity2.exe
  dinput8.dll
  LiteralCrab.asi
  LiteralCrab.ini
  mods/                  optional folder mods
  toyboxes/              optional world packages
```

The default is borderless with a 120 FPS cap, automatic VSync, FOV and HUD corrections, and folder mods enabled. Alt+Enter switches between borderless and windowed. The game still pauses when it loses focus.

## Choose a feature

Close the game, change the existing entry in `LiteralCrab.ini` and restart. **Back up your saves before testing custom figures, unlocking skills or editing large worlds.** Start with one change.

| Goal | Setting or first step | Guide |
| --- | --- | --- |
| Adjust FPS, brightness, FOV or mouse scaling | Try `[Display] FrameLimit=60` for a 60 FPS cap | [Graphics](docs/graphics-settings.md) |
| Reduce startup delays and mouse hitches | Controller detection, archive preload and a 3 ms message budget are on by default | [Performance](docs/performance.md) |
| See more distant buildings, cars or props | Try `[Display] ShowWholeCity=1` in New York | [Draw distance](docs/draw-distance.md) |
| Use visitors in story playsets and Toy Box Games | `[Gameplay] CharactersInAnyPlayset=1`, then My Collection | [Character freedom](docs/character-freedom.md) |
| Give player 1's character level 20 and all skills | `[Gameplay] UnlockSkillsKey=F5`, then press F5. **The game saves immediately.** | [Key choices](docs/configuration.md#gameplay) |
| Browse local worlds, including compatible DI1 imports | `[ToyBoxes] Enabled=1`, put packages in `toyboxes/` | [Toy Box Share](docs/toyboxes.md) |
| Raise the editor's seven meter thresholds | `[ToyBox] LimitScale=1.5`, up to 4 | [Editor limits](docs/toybox-limits.md) |

Keep `[Mods] Enabled=1` for folder mods, story visitors, whole-city view, extended traffic and built-in fixes for car reactions, footsteps, car/Toy Box audio and unlisted custom sound banks. Toy Box Share, editor limits and the skill key work independently. [All settings and defaults](docs/configuration.md)

## Make a mod

- [Try the Lua example](docs/modding.md) to read a Toy Box setting without changing it. The loader also supports script overrides, loose assets and ZIP asset packages.
- [Create a character](docs/custom-characters.md) from a [source in the game](docs/character-sources.md) or your own DI2-format PC model. The loader cannot import Blender, FBX, OBJ or glTF directly.
- [Customize the figure](docs/custom-characters-reference.md) with tools, stats, skills, a PNG or DDS portrait and private DDS textures. `ExportAssets=1` exports reference files locally. Keep game assets out of shared packages.
- [Adapt a DI1 mod](docs/di1-compatibility.md) before relying on its scripts, shaders or sound settings.

## Limits and reporting

Zurg has been played in a Toy Box. Custom cars, private models, persistence after removing a figure and some cross-playset attacks still need gameplay testing. Mission requirements remain in effect. Imported worlds and server downloads are experimental. Disney accounts and online multiplayer are unavailable through this mod.

Read the [FAQ](docs/faq.md) or [troubleshooting guide](docs/troubleshooting.md). Keep a copy of the log **before restarting** and remove personal paths and server addresses before sharing it.

## Update or remove

Close the game and keep a copy of the previous ASI, INI and saves. For an update, replace the ASI and merge your preferences into the new INI. Keep character identifiers stable. To disable LiteralCrab, move its ASI outside the game folder. Leave shared loaders and other mods in place. Disabling the plugin cannot undo saved skill changes or remove toys already placed.

## Build from source

Use Visual Studio 2022 with C++ tools, a Windows SDK and CMake 3.21 or newer. From the repository root in PowerShell, run

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A Win32
cmake --build build --config Release --parallel 1 -- /nr:false
ctest --test-dir build -C Release --output-on-failure
python tools/audit_artifacts.py
```

Find the ASI and default INI in `build/Release/`. Run `cmake --build build --config Release --target package` to create a ZIP with the guides and examples. Verify the package with `python tools/audit_artifacts.py build/LiteralCrab-DI2-<version>.zip` using Python 3. Set `DI2_EXE` to the full executable path before CTest for installed-game checks. Some checks require separate local fixtures. Tests never launch the game. Proprietary files are excluded.

## Polski

**LiteralCrab 1.0.1** jest przeznaczony do Windows Gold Edition. Pobierz [paczkę wydania](https://github.com/GregoriousX/LiteralCrab-2.0/releases), jeśli jest dostępna, lub [skompiluj źródła](#build-from-source). Przy zamkniętej grze umieść ASI i INI obok `DisneyInfinity2.exe`. Użyj jednego 32-bitowego loadera ASI. Układ plików pokazano [wyżej](#install). Po starcie sprawdź wersję i wpis `READY` w `LiteralCrab.log`.

Domyślnie działa tryb bez ramek z limitem 120 FPS. Alt+Enter przełącza tryb okna. [Tabela ustawień](docs/configuration.md) opisuje też opcje startu, pada i rozgrywki. Włączaj je pojedynczo przy zamkniętej grze. Przed testami postaci i większych światów skopiuj zapisy. Skrót odblokowuje umiejętności tylko graczowi 1 i od razu zapisuje zmianę.

Zacznij od [przykładu Lua](docs/modding.md#polski), [własnej postaci](docs/custom-characters.md#polski) lub [importu świata](docs/toyboxes.md#polski). Samochody jako własne figurki, trwałość postępów po usunięciu moda i część ataków poza macierzystym światem wymagają testów. Przy aktualizacji zachowaj poprzednie pliki i przenieś ustawienia do nowego INI. Aby wyłączyć moda, przenieś ASI poza folder gry. Zmiany w zapisach pozostaną. [Pomoc i zgłaszanie błędów](docs/troubleshooting.md#polski)

## Credits and license

Based on [CrabeLoader](https://github.com/LucasLhomme/CrabeLoader) and [LiteralCrab for DI1](https://github.com/GregoriousX/LiteralCrab). Playset research from [InfinityUnlocked](https://github.com/philparkinson1204/InfinityUnlocked). Uses [MinHook](https://github.com/TsudaKageyu/minhook), Hacker Disassembler Engine and zlib puff. Tests use Lua 5.1.5. See [NOTICE.txt](NOTICE.txt) for attribution and third-party licenses and [LICENSE](LICENSE) for GNU GPL v3.
