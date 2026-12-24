# LiteralCrab 2.0 mods for Disney Infinity 2.0

## English

The DI2 loader uses the same manifest and script conventions as LiteralCrab for DI1. It supports Lua source overrides, patches, loose replacement assets and ordinary ZIP asset packages. Mods need DI2-compatible script targets and assets; compatibility with a DI1 manifest alone is not enough.

Put each mod in `mods/<folder>/` beside `LiteralCrab.asi`. Restart after installing, removing or changing configuration. `[Mods] Enabled=0` disables mod discovery. With no usable script or asset targets, no mod hooks are installed. `Trace=1` logs chunk names and asset requests for diagnosis; leave it off during normal play.

The optional `[ToyBox] LimitScale` in 0.7.0 is a built-in Lua data patch, independent of folder mod discovery. Values above 1 require the Lua hook even with no folder mods. It runs after mod patches; do not scale the same thresholds twice in a separate mod. See [Toy Box limits](toybox-limits.md).

Version 0.8.0 adds the built-in [Toy Box Share menu](toyboxes.md), also independent of folder mods. Its menu patch requires the Lua hook. Chunk identities are read from little- or big-endian Lua 5.1 headers, including the shipped DI2 presentation menu bytecode.

```text
mods/my_mod/
  mod.ini
  user.ini               # optional player preferences
  patches/example.lua
  replace/example.lua
  assets/ui/example.mtb  # optional loose asset
  my_assets.zip          # optional ZIP with an assets/ tree
```

Example manifest (replace the example target with a chunk actually found in DI2):

```ini
[Mod]
Name=My DI2 mod
Enabled=1

[Options]
ShowExtras=1
Label=hello

[Patch]
Presentation/Example.lua=patches/example.lua

[Override]
GameDB/Example.lua=replace/example.lua
```

`user.ini` can override `[Mod] Enabled` and options declared by the mod. Folder names determine load order, compared case-insensitively. If multiple mods override the same script or asset, the first wins and a conflict is logged. Patches compose in load order; repeated `[Patch]` keys are supported.

A patch receives the chunk's first return value, its options, a logger and the chunk's environment:

```lua
local result, options, log, environment = ...
if type(result) == "table" and options.ShowExtras == 1 then
    result.MyExtra = options.Label
    log("extra configured")
end
```

The wrapper preserves the game's results, arguments and errors. Patch errors are logged; a failed override compilation falls back to the original game chunk. Script files must contain source text, stay inside the mod folder after resolving links, and be between 1 byte and 4 MiB. UTF-8 with a byte-order mark is accepted, here and in `.lua`, `.dnax`, `.btx` and `.bmx` asset files. A missing or invalid script skips its whole mod. Other valid mods continue to load.

Chunk names ignore case, a leading `@`/`=`, and slash direction. Names match a complete path or a suffix starting at a directory boundary. Prefer full paths. Unnamed chunks can be targeted using `contains:<marker>`, where the exact, case-sensitive marker is at least eight bytes. This syntax applies to unnamed source or bytecode chunks; named chunks are matched by name. INI trims edge spaces, and markers cannot contain `=`.

Patches receive basic functions from the game's own Lua 5.1 base, table, string and math libraries, even when the game creates a data-only state without libraries. The loader also provides `pairs`, `ipairs`, `math.pi`, `math.huge`, and `LiteralCrab.has(name)`. While `[Gameplay] CharactersInAnyPlayset=1` and its native half is installed, patches can call `RegisterPlaysetAvatars` and `IsRegisteredAvatar`. Other DI1 native adapters and `[Engine]` features have not been ported: `has()` returns false for them, and requested engine features are logged as unavailable. DI1 mods still need DI2-specific chunk names, data, asset formats and gameplay logic. The loader does not provide raw memory access, file/process APIs, or DI1 addresses. Patches share the game's Lua environment; they are not a sandbox.

Asset mods mirror the game's `assets` tree. For an archive member, use the archive directory plus its member path: a file `example.mtb` inside `assets/ui/ui.zip` becomes `assets/ui/example.mtb`. Texture `.tbody` files are matched globally as `textures/<filename>`. Assets inside archives are served through DI2's verified whole-file loader; the game's archives are never rewritten. Files the game keeps outside its archives (`.bik`, `.fsb`, `.fev`, `.dlg`, `.name`) are redirected on read. A mod can replace them or add new ones, also in folders the game does not have. If a replacement cannot be opened, the original is used and the log says so. Writes and creations remain on the original path. Packaged files of these types are cached in `mods/.cache/`; archive members are read on demand. Files requested through other native or streaming paths have not been verified.

ZIP packages support Store and Deflate, with CRC validation. Encryption, split archives and ZIP64 are unsupported. A whole replacement archive can also be supplied below `assets/`; its members are indexed individually. ZIPs package assets; Lua patch/override source remains loose beside `mod.ini`. Distribute your own changes without bundled game files or extracted game scripts.

### Custom characters

A `[Character]` section in `mod.ini` adds a playable character of the mod's own, with its own figure, model, tools and skills. See [Custom characters](custom-characters.md).

## Polski

Loader DI2 zachowuje format `mod.ini` i `user.ini` z LiteralCraba DI1. Obsługuje podmianę źródła Lua, łatki, luźne assety i paczki ZIP z drzewem `assets/`. Wersja 0.5.0 przeszła testy automatyczne i sprawdzenie sygnatur EXE; działanie modów w rozgrywce DI2 wymaga jeszcze weryfikacji.

Każdy mod umieść w `mods/<folder>/` obok ASI. Po zmianach uruchom grę ponownie. `[Mods] Enabled=0` wyłącza loader; bez użytecznych celów modów nie są zakładane dodatkowe haki. `Trace=1` zapisuje nazwy chunków i żądania assetów. Przykłady manifestu i łatki powyżej są wspólne dla obu wersji językowych.

Opcja `[ToyBox] LimitScale` z 0.7.0 jest osobną wbudowaną łatką danych Lua, działającą po łatkach modów. Przy wartości powyżej 1 używa hooka Lua także bez modów folderowych i przy `[Mods] Enabled=0`. Nie skaluj tych samych progów ponownie innym modem. [Szczegóły limitów](toybox-limits.md).

W 0.8.0 dodano [menu Toy Box Share](toyboxes.md), również niezależne od modów folderowych i wymagające hooka Lua. Nazwy chunków są rozpoznawane w nagłówkach little- i big-endian, w tym rzeczywistym bytecode menu DI2.

`user.ini` nadpisuje włączenie moda i jego zadeklarowane opcje. Kolejność wyznaczają nazwy folderów bez rozróżnienia wielkości liter. Przy konflikcie podmian wygrywa pierwszy mod, a łatki składają się w kolejności ładowania. Błędna kompilacja podmiany zachowuje oryginalny chunk; błąd łatki jest logowany. Brakujący albo nieprawidłowy plik Lua pomija cały mod. Źródła muszą mieć 1 bajt–4 MiB i pozostawać wewnątrz folderu moda także po rozwiązaniu dowiązań.

Nazwy chunków ignorują wielkość liter, początkowe `@`/`=` i kierunek separatorów. Można użyć całej ścieżki albo jej końcówki zaczynającej się na granicy folderu. Dla chunków bez nazwy służy `contains:<marker>`: dokładny, rozróżniający wielkość liter tekst o długości minimum ośmiu bajtów, bez `=`. Łatka dostaje wynik chunka, opcje, logger i środowisko gry. Podstawowe biblioteki Lua są dostępne również przy ładowaniu tabel danych.

Przy `[Gameplay] CharactersInAnyPlayset=1` i zainstalowanej części natywnej łatki mogą wołać `RegisterPlaysetAvatars` oraz `IsRegisteredAvatar`. Pozostałe adaptery natywne DI1 i funkcje `[Engine]` nie są przeniesione; ich dostępność należy sprawdzać przez `LiteralCrab.has()`. Zgodność manifestu nie gwarantuje zgodności samego moda z DI2. Skrypty pracują w środowisku Lua gry i nie są izolowane.

Assety odwzorowują drzewo `assets`. Członek `example.mtb` z `assets/ui/ui.zip` trafia do `assets/ui/example.mtb`; tekstury `.tbody` są wyszukiwane jako `textures/<nazwa>`. ZIP-y używają Store lub Deflate, z kontrolą CRC; szyfrowanie, archiwa dzielone i ZIP64 nie są obsługiwane. ZIP-y pakują assety, a źródła łatek Lua pozostają luźnymi plikami. Archiwa gry nie są przebudowywane. Odczyty plików dyskowych są przekierowywane, zapis pozostaje oryginalny. Obsługa innych ścieżek odczytu i streamingu nie została potwierdzona. Nie dołączaj plików gry do dystrybucji moda.

Sekcja `[Character]` w `mod.ini` dodaje własną grywalną postać z osobną figurką, modelem, narzędziami i umiejętnościami. Opis: [Własne postacie](custom-characters.md#polski).
