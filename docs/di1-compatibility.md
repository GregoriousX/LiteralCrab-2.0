# Moving from Disney Infinity 1.0

[README](../README.md) · [Polski](#polski)

Keep the original mod intact. Work on a copy, back up your DI2 saves and test one change at a time in a new Toy Box.

| What you have | What to do in DI2 |
| --- | --- |
| A DI1 plugin or INI | Install the DI2 ASI and use its [own INI](configuration.md). Bring over individual preferences. |
| A Lua mod | Keep the manifest layout. Check each DI2 chunk name, data table and adapter with [Trace and LiteralCrab.has](modding.md). DI1 engine features are unavailable. |
| A character | Keep `Name` and `SkuId` stable. Check [Source](character-sources.md) and choose a DI2 template of the same type. A car needs a car template. |
| Private assets | `character-assets` is detected before `files`. Use `AssetDirectory` to select one explicitly. DI1 native `.sx` scripts and materials requiring absent shaders are rejected. |
| Projectiles, audio or voice | Legacy `ItemProjectile...`, `ItemDisplayName`, `[Character.Audio]` and `[Character.Voice]` are ignored. Rebuild tools using [ToolData](custom-characters-reference.md#tooldata). |
| A world | Put a copy of the package in `toyboxes/`. Compatible version 31 worlds use [native migration](toyboxes.md). Test toys and logic individually. |

If DI2 already contains the character, first try the manifest with the private `characters/` subtree moved outside the test mod. Restore compatible resources one group at a time. Check the first rejection in the log after each restart. A successful registration confirms preparation only. Check movement, attacks, abilities and saved progress separately.

## Polski

Zachowaj oryginał. Zrób kopię zapisów DI2 i testuj kopię moda w nowym Toy Boksie.

1. Użyj ASI i [ustawień DI2](configuration.md). Przenieś pojedyncze preferencje. Sprawdź nazwy skryptów i tabele przez `Trace`, a dostępność funkcji przez `LiteralCrab.has`. Funkcje silnika z DI1 są niedostępne.
2. Zachowaj `Name` i `SkuId` postaci. Sprawdź [źródło](character-sources.md) i typ szablonu. Samochód wymaga samochodu.
3. Loader szuka `character-assets` przed `files`. `AssetDirectory` wskazuje konkretny folder. Skrypty `.sx` z DI1 i materiały z brakującymi shaderami są odrzucane. Jeśli DI2 ma tę postać, przenieś prywatne `characters/` poza kopię moda i przywracaj zasoby grupami.
4. Loader pomija `ItemProjectile...`, `ItemDisplayName`, `[Character.Audio]` i `[Character.Voice]`. Narzędzia opisz w [ToolData](custom-characters-reference.md#tooldata).
5. Kopię świata w wersji 31 umieść w `toyboxes/`. [Migracja](toyboxes.md#polski) wymaga sprawdzenia zabawek i logiki. Po każdym restarcie sprawdzaj log. Osobno przetestuj ruch, ataki, umiejętności i postępy.
