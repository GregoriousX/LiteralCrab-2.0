# Toy Box Share

Toy Box Share adds **Community Content / Toy Box Share** to the **Toy Box submenu**, using the game's own browsing screens. It can list local packages without signing in to a Disney account. Optional servers can supply additional packages.

## Enable it

Edit `LiteralCrab.ini` and restart:

```ini
[ToyBoxes]
Enabled=1
Servers=
MaxToyBoxes=5000
ServerMaxPackageMB=32
ServerMirrorMB=1024
```

The distributed default is `Enabled=0`. This built-in feature works independently of `[Mods] Enabled`, which controls folder mods.

## Local packages

Create a `toyboxes` folder beside `LiteralCrab.asi` and place your packages there:

```text
DisneyInfinity2.exe
LiteralCrab.asi
LiteralCrab.ini
toyboxes/
  MyToyBox.zip
  MoreBoxes/
    AnotherToyBox.zip
```

Ordinary ZIPs and loose save files are supported, including packages with several Toy Boxes. ZIPs are recommended to keep each package's files together. The importer recognizes files by content: shared Toy Boxes (`U`, `UH`, `UC`) and ordinary Toy Box saves (`SRR`, `SHRR`, `SCRR`), including DI2's lettered world slots.

For a single Toy Box, filenames can vary. When a loose folder contains several, keep matching numeric suffixes on each world's data, header and screenshot. Identical world data is listed once. Restart after changing packages.

Open the Toy Box submenu, choose Toy Box Share, then **My Toy Boxes** for local content or **Disney's Toy Boxes** for configured servers. Choose a box and **Play Now**. The catalogue does not require a Disney account.

## DI1 and console packages

Compatible DI1 packages are accepted through DI2's native migration for save version 31. Versions 63, 79 and 95 are also supported, including recognized PC and encrypted console containers.

Format support does not guarantee that every old toy, script or world behaves identically in DI2. The required world must be installed. Menus, hubs, Hall of Heroes and introduction progress are excluded. Playing imported worlds is still experimental.

## Your saves and source packages

Imports appear only in the Toy Box Share catalogue (**My Toy Boxes** and **Disney's Toy Boxes**) as read-only entries. Ordinary menus filter imported slots. When a real save uses the same slot, that save takes priority. The menu checks the last profile whose native file scan completed. Switching profiles is covered by an automated test. Simultaneous profile menus have not been verified. If a save looks missing, stop before saving, set `[ToyBoxes] Enabled=0` and restart with the correct profile. The importer does not copy them into your player-save folder or overwrite source packages. It writes converted data to `toyboxes/.cache/` and leaves ordinary game saving to the game.

To remove an imported box, remove its source package while the game is closed and restart. Cloud upload, download and deletion actions are disabled for the imported catalogue. This feature does not restore Disney's cloud service or multiplayer.

The first scan can take longer for a large collection. Local conversion runs in the background at startup; the first catalogue listing may wait for it. Packages arriving later from a server appear on a subsequent listing or after restarting.

## Optional servers

**Server downloads are experimental.** Leave `Servers` empty for local packages only. To use a server, provide an HTTP(S) folder URL:

```ini
[ToyBoxes]
Enabled=1
Servers=https://example.org/toyboxes/
```

Separate several URLs with spaces. The server can provide `index.txt`, with one relative package path per line, or an HTML directory listing. Subfolders are supported. Packages are mirrored into `toyboxes/.cache/servers/`. Updates need room for a temporary download. When the mirror is full, the loader keeps the previous copy. Increase `ServerMirrorMB` to let the update fit. Unavailable servers keep their cached copies; an empty `Servers` setting makes no requests and excludes old server mirrors from the catalogue.

## Limits and troubleshooting

| Setting | Default | Accepted values |
| --- | --- | --- |
| `MaxToyBoxes` | `5000` | `1`–`20000` listed Toy Boxes. |
| `ServerMaxPackageMB` | `32` | `1`–`1024` MB per downloaded package. |
| `ServerMirrorMB` | `1024` | `16`–`65536` MB for mirrored packages. |

Invalid values use the defaults. Corrupt, unsupported or oversized files are skipped and explained in `LiteralCrab.log`. If a box is missing, check its format, matching companion files, required world and the log. Do not bundle copyrighted game assets with a package distribution.

## Polski

Ustaw `[ToyBoxes] Enabled=1`. Pozostaw puste `Servers` dla trybu lokalnego. Włóż kopię ZIP lub komplet plików świata i nagłówka do `toyboxes/` obok ASI. Przy wielu światach zachowaj odpowiadające sobie numery plików. Uruchom grę ponownie i otwórz **Toy Box → Toy Box Share → My Toy Boxes → Play Now**. Zgodne światy DI1 w wersji 31 korzystają z migracji gry. Zabawki i logika mogą działać inaczej.

Importy są tylko do odczytu. Przekonwertowane dane trafiają do `toyboxes/.cache/`. Aby usunąć import lokalny, przy zamkniętej grze przenieś paczkę poza `toyboxes/`. Przy kolizji numerów pierwszeństwo ma prawdziwy zapis. Menu korzysta z ostatniego ukończonego skanowania profilu. Zmianę profilu sprawdzono automatycznie, równoczesnych menu nie sprawdzono. Gdy brakuje zapisu, niczego nie zapisuj. Ustaw `[ToyBoxes] Enabled=0` i sprawdź właściwy profil po restarcie.

Pobieranie z serwerów jest eksperymentalne. Adresy HTTP(S) oddzielaj spacjami. Serwer może używać `index.txt` lub listy HTML. Aktualizacja wymaga miejsca na plik tymczasowy. Gdy zabraknie miejsca, loader zachowa poprzednią kopię. Zwiększ `ServerMirrorMB`, żeby zmieścić aktualizację. Puste `Servers` wyłącza pobieranie i ukrywa kopie serwerowe. [Ustawienia i limity](configuration.md#toyboxes).

[Back to README](../README.md)
