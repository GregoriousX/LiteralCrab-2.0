# LiteralCrab 2.0 mods for Disney Infinity 2.0

## English

The DI2 loader uses the same manifest and script conventions as LiteralCrab for DI1. It supports Lua source overrides, patches, loose replacement assets and ordinary ZIP asset packages. Mods need DI2-compatible script targets and assets; compatibility with a DI1 manifest alone is not enough.

Put each mod in `mods/<folder>/` beside `LiteralCrab.asi`. Restart after changes. `[Mods] Enabled=0` disables discovery and dependent built-ins, including story visitors, whole-city view and traffic extensions. With mods enabled, built-in audio and reaction fixes can run even with an empty folder. [Toy Box limits](toybox-limits.md) and [Toy Box Share](toyboxes.md) can activate Lua independently.

### Try a read-only patch

1. Copy the [example manifest](../examples/mods/example/mod.ini) and its [patch](../examples/mods/example/patches/example.lua) to `mods/example/`. Keep `patches/example.lua` under it.
2. Keep `[Mods] Enabled=1` in `LiteralCrab.ini`. The sample ships disabled. Create `mods/example/user.ini` with these lines.

```ini
[Mod]
Enabled=1
```

3. Restart, enter a Toy Box and search `LiteralCrab.log` for `Toy Box meter SystemRam=`. The sample reads the meter value before built-in scaling. It leaves the table unchanged. Set `Enabled=0` in `user.ini` to disable the sample.

The manifest targets `toyboxstats_limits.lua` by name and `contains:ToyBoxLimits` for unnamed chunks. A patch receives the first return value, mod options, a logger and the chunk environment. `[Override]` maps a target to replacement Lua source. `[Patch]` runs after the chunk.

The example uses these entries in `mod.ini`.

```ini
[Options]
Label=Toy Box meter

[Patch]
toyboxstats_limits.lua=patches/example.lua
contains:ToyBoxLimits=patches/example.lua
```

To change the prefix, add `[Options]` and `Label=My meter` to `user.ini`. The patch reads `options.Label`. Keep `mod.ini` unchanged so your preferences stay separate when you update the mod.

### Conflicts and diagnostics

`user.ini` can override `[Mod] Enabled` and declared `[Options]`. Folder names determine load order, compared case-insensitively. The first override for a given script or asset wins. Patches compose in load order, including repeated `[Patch]` keys. Check the log for conflicts. Set `[Mods] Trace=1` temporarily to identify a real DI2 target. Avoid scaling the same limits in two patches. See [DI1 compatibility](di1-compatibility.md).

The wrapper preserves the game's results, arguments and errors. Patch errors are logged; a failed override compilation falls back to the original game chunk. Script files must contain source text, stay inside the mod folder after resolving links, and be between 1 byte and 4 MiB. UTF-8 with a byte-order mark is accepted, here and in `.lua`, `.dnax`, `.btx` and `.bmx` asset files. A missing or invalid script skips its whole mod. Other valid mods continue to load.

Chunk names ignore case, a leading `@`/`=`, and slash direction. Names match a complete path or a suffix starting at a directory boundary. Prefer full paths. Unnamed chunks can be targeted using `contains:<marker>`, where the exact, case-sensitive marker is at least eight bytes. This syntax applies to unnamed source or bytecode chunks; named chunks are matched by name. INI trims edge spaces, and markers cannot contain `=`.

Patches receive basic functions from the game's own Lua 5.1 base, table, string and math libraries, even when the game creates a data-only state without libraries. The loader also provides `pairs`, `ipairs`, `math.pi`, `math.huge`, and `LiteralCrab.has(name)`. While `[Gameplay] CharactersInAnyPlayset=1` and its native half is installed, patches can call `RegisterPlaysetAvatars` and `IsRegisteredAvatar`. Other DI1 native adapters and `[Engine]` features have not been ported: `has()` returns false for them, and requested engine features are logged as unavailable. DI1 mods still need DI2-specific chunk names, data, asset formats and gameplay logic. The loader does not provide raw memory access, file/process APIs, or DI1 addresses. Patches share the game's Lua environment; they are not a sandbox.

Asset mods mirror the game's `assets` tree. For an archive member, use the archive directory plus its member path: a file `example.mtb` inside `assets/ui/ui.zip` becomes `assets/ui/example.mtb`. Texture `.tbody` files are matched globally as `textures/<filename>`. Assets inside archives are served through DI2's verified whole-file loader; the game's archives are never rewritten. Files the game keeps outside its archives (`.bik`, `.fsb`, `.fev`, `.dlg`, `.name`) are redirected on read. A mod can replace them or add new ones, also in folders the game does not have. If a replacement cannot be opened, the original is used and the log says so. Writes and creations remain on the original path. Packaged files of these types are cached in `mods/.cache/`; archive members are read on demand. Files requested through other native or streaming paths have not been verified.

ZIP packages support Store and Deflate, with CRC validation. Encryption, split archives and ZIP64 are unsupported. A whole replacement archive can also be supplied below `assets/`; its members are indexed individually. ZIPs package assets; Lua patch/override source remains loose beside `mod.ini`. Distribute your own changes without bundled game files or extracted game scripts.

### Custom characters

A `[Character]` section in `mod.ini` adds a playable character of the mod's own, with its own figure, model, tools and skills. See [Make your own character](custom-characters.md) and the template `examples/mods/my-character`.

## Polski

W `mods/<folder>/` obok ASI umieść folder moda. `[Mods] Enabled=0` wyłącza mody folderowe oraz zależne funkcje, w tym gości fabularnych, widok całego miasta i zwiększony zasięg ruchu. Przy włączonych modach wbudowane poprawki dźwięku i reakcji mogą działać bez dodatkowych plików. [Limity](toybox-limits.md) i [Toy Box Share](toyboxes.md) mogą korzystać z Lua niezależnie.

Skopiuj [manifest](../examples/mods/example/mod.ini) wraz z [łatką](../examples/mods/example/patches/example.lua) do `mods/example/`, zachowując podfolder `patches`. Zostaw `[Mods] Enabled=1` w głównym INI. W `mods/example/user.ini` wpisz sekcję `[Mod]` i poniżej `Enabled=1`. Po restarcie wejdź do Toy Box i wyszukaj `Toy Box meter SystemRam=` w logu. Przykład odczytuje wartość przed wbudowanym skalowaniem. Wyłącz go przez `Enabled=0`. Do identyfikacji skryptów i zasobów włącz chwilowo `[Mods] Trace=1`. [Przenoszenie z DI1](di1-compatibility.md#polski).

Aby zmienić prefiks wpisu w logu, dodaj w `user.ini` sekcję `[Options]` z `Label=My meter`. Łatka odczytuje `options.Label`.

`user.ini` nadpisuje włączenie moda i jego zadeklarowane opcje. Kolejność wyznaczają nazwy folderów bez rozróżnienia wielkości liter. Przy konflikcie podmian wygrywa pierwszy mod, a łatki składają się w kolejności ładowania. Błędna kompilacja podmiany zachowuje oryginalny chunk; błąd łatki jest logowany. Brakujący albo nieprawidłowy plik Lua pomija cały mod. Źródła muszą mieć 1 bajt–4 MiB i pozostawać wewnątrz folderu moda także po rozwiązaniu dowiązań.

Nazwy chunków ignorują wielkość liter, początkowe `@`/`=` i kierunek separatorów. Można użyć całej ścieżki albo jej końcówki zaczynającej się na granicy folderu. Dla chunków bez nazwy służy `contains:<marker>`: dokładny, rozróżniający wielkość liter tekst o długości minimum ośmiu bajtów, bez `=`. Łatka dostaje wynik chunka, opcje, logger i środowisko gry. Podstawowe biblioteki Lua są dostępne również przy ładowaniu tabel danych.

Przy `[Gameplay] CharactersInAnyPlayset=1` i zainstalowanej części natywnej łatki mogą wołać `RegisterPlaysetAvatars` oraz `IsRegisteredAvatar`. Pozostałe adaptery natywne DI1 i funkcje `[Engine]` nie są przeniesione; ich dostępność należy sprawdzać przez `LiteralCrab.has()`. Zgodność manifestu nie gwarantuje zgodności samego moda z DI2. Skrypty pracują w środowisku Lua gry i nie są izolowane.

Assety odwzorowują drzewo `assets`. Członek `example.mtb` z `assets/ui/ui.zip` trafia do `assets/ui/example.mtb`; tekstury `.tbody` są wyszukiwane jako `textures/<nazwa>`. ZIP-y używają Store lub Deflate, z kontrolą CRC; szyfrowanie, archiwa dzielone i ZIP64 nie są obsługiwane. ZIP-y pakują assety, a źródła łatek Lua pozostają luźnymi plikami. Archiwa gry nie są przebudowywane. Odczyty plików dyskowych są przekierowywane, zapis pozostaje oryginalny. Obsługa innych ścieżek odczytu i streamingu nie została potwierdzona. Nie dołączaj plików gry do dystrybucji moda.

Sekcja `[Character]` w `mod.ini` dodaje własną grywalną postać z osobną figurką, modelem, narzędziami i umiejętnościami. Opis: [przewodnik krok po kroku](custom-characters.md#polski), szablon: `examples/mods/my-character`.
