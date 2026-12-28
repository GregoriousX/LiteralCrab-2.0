# Changelog

[README](README.md) · [Settings](docs/configuration.md)

These notes track development builds. A version here does not imply a published binary. See [Releases](https://github.com/GregoriousX/LiteralCrab-2.0/releases) for available packages.

To historia wersji roboczych. Dostępne paczki znajdują się w [wydaniach](https://github.com/GregoriousX/LiteralCrab-2.0/releases).

## 0.9.45

| Area | English | Polski |
| --- | --- | --- |
| Toy Box Games | `CharactersInAnyPlayset=1` opens all character categories, playable cars (`AllowCars`) and custom figures in Disney and Marvel Toy Box Games while keeping Power Disc SKU checks. | `CharactersInAnyPlayset=1` otwiera wszystkie kategorie postaci, grywalne samochody (`AllowCars`) oraz własne figurki w Disney i Marvel Toy Box Games z zachowaniem sprawdzania SKU dla Power Disców. |
| Car audio | Pinned car engine, body, tire and weapon banks (`weapons.fev`) on `vehicle_avatarcar.auto` and shared avatar sound groups on Toy Box Games / `Playset.toybox` so looping engines and car weapons work across zone transitions. | Przypięto banki silnika, karoserii, opon i uzbrojenia aut (`weapons.fev`) w `vehicle_avatarcar.auto` oraz wspólne grupy dźwięków w Toy Box Games i `Playset.toybox`, aby silniki i broń aut działały przy zmianach stref. |
| Custom audio | Added heap-reserve fallback for unlisted `.fev`, FMOD group and `.fsb` banks, `project:group` / `.dlg` / `.fsb` preloads, `sound/` mounting from `AssetDirectory`, missing/boolean `LoadAudio` voice fallbacks, and automatic template engine fallback for custom cars (`CarAudio::StartEngine`). | Dodano obsługę banków `.fev`, grup FMOD i `.fsb` spoza statycznej tabeli pamięci z kontrolą wolnej sterty audio, preloading `projekt:grupa` / `.dlg` / `.fsb`, montowanie `sound/` z `AssetDirectory`, domyślny dobór głosu przy pustym `LoadAudio` oraz fallback silnika z szablonu dla własnych samochodów (`CarAudio::StartEngine`). |

## 0.9.44

| Area | English | Polski |
| --- | --- | --- |
| Toy Box Share | The menu checks the last scanned profile when a real save and an import share a slot. | Przy kolizji numerów menu sprawdza ostatnio przeskanowany profil. |
| DDS | Reject unsupported pixel formats and incomplete or impossible mip chains. | Loader odrzuca błędne formaty pikseli i niepełne lub niemożliwe łańcuchy mipmap. |
| Characters | Rejected figures leave no private assets or redirects in the loader index, including on portrait failure. | Odrzucona postać nie pozostawia zasobów ani przekierowań w indeksie, także po błędzie ikony. |
| City | `ShowWholeCity` respects disabled mods even with Toy Box features active. | `ShowWholeCity` respektuje wyłączenie modów także przy aktywnych opcjach Toy Box. |
| Props | Update live distances only after both constructor changes succeed. | Zasięgi aktywnych obiektów zmieniają się dopiero po obu udanych zmianach konstruktora. |

## Earlier development builds

| Build | English | Polski |
| --- | --- | --- |
| 0.9.43 | Skip incomplete Loki and Green Goblin entries when loading other worlds. Gameplay check pending. | Pomijanie niepełnych wpisów Lokiego i Zielonego Goblina. Potrzebny test w grze. |
| 0.9.42 | Detect private folders automatically, recognize older manifests and check shaders. | Wykrywanie folderów prywatnych, starszych manifestów i brakujących shaderów. |
| 0.9.41 | PNG and DDS portraits with flexible file lookup. | Portrety PNG i DDS z wyszukiwaniem plików. |
| 0.9.40 | Support playable car sources for custom figures. | Samochody jako źródła własnych figurek. |
| 0.9.39 | Export reference assets and replace individual textures. | Eksport plików wzorcowych i podmiana pojedynczych tekstur. |
| 0.9.37–38 | Optional skill unlock key and faster startup with no DirectInput controller. | Opcjonalny skrót do umiejętności i szybszy start bez pada DirectInput. |
| 0.9.36 | Custom playable figures in My Collection. | Własne grywalne figurki w kolekcji. |
