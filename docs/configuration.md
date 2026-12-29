# LiteralCrab.ini · 1.0.1

[README](../README.md) · [Default INI](../LiteralCrab.ini) · [Troubleshooting](troubleshooting.md)

Close the game, edit the existing key under the matching heading and restart. Use a decimal point. Switches use 1 for on and 0 for off. `default` leaves the native setting unchanged. **M** requires `[Mods] Enabled=1`.

Zamknij grę, zmień istniejący wpis w odpowiedniej sekcji i uruchom grę ponownie. Używaj kropki dziesiętnej. 1 włącza, 0 wyłącza, `default` zachowuje ustawienie gry. **M** wymaga `[Mods] Enabled=1`.

## Display

[Graphics](graphics-settings.md) · [Performance](performance.md) · [Distances](draw-distance.md)

| Key | Default | English | Polski |
| --- | --- | --- | --- |
| `Mode` | `borderless` | Also `windowed` or `fullscreen` | Bez ramek, w oknie lub pełny ekran |
| `AltEnter` | `1` | Toggle windowed and borderless | Alt+Enter przełącza tryby okna |
| `RememberMode` | `1` | Save the toggle in the INI | Zapamiętaj tryb w INI |
| `KeepVisibleOnFocusLoss` | `1` | Keep picture visible while paused | Zachowaj obraz po Alt+Tab, gra pauzuje |
| `UnlockResolutions` | `1` | Offer driver modes, 480–32767 per side | Tryby sterownika, 480–32767 na bok |
| `FixFOV` | `1` | Extend view on the longer axis | Poszerz pole widzenia na dłuższej osi |
| `FixUIAspect` | `1` | Center the HUD in 16:9 | Wyśrodkuj interfejs w 16:9 |
| `FrameLimit` | `120` | 15–1000 FPS, 0 uncapped | 15–1000 FPS, 0 bez limitu |
| `VSync` | `auto` | `on`, `off` or automatic by cap and refresh rate | Włączona, wyłączona lub według limitu i odświeżania |
| `DetailDistance` | `default` | Small object visibility, 1–8 | Zasięg detali, 1–8 |
| `ShowWholeCity` | `0` | **M** Draw all New York blocks on one screen | **M** Cały Nowy Jork na jednym ekranie |
| `PropDistance` | `default` | Street furniture, 1–3 | Latarnie i inne obiekty uliczne, 1–3 |
| `TrafficDistance` | `default` | **M** Moving traffic, 1–2 | **M** Zasięg ruchu ulicznego, 1–2 |
| `ParkedCarDistance` | `default` | **M** Parked cars, 1–3 | **M** Zaparkowane auta, 1–3 |
| `MessageBudget` | `3` | Window messages per frame, 0–50 ms, 0 unlimited | Obsługa komunikatów na klatkę, 0–50 ms, 0 bez limitu |
| `SleeplessWindow` | `0` | Experimental. Skip the 1 ms frame wait | Eksperymentalne pomijanie 1 ms oczekiwania |
| `ScaleMouse` | `1` | Map pointer to render size | Dopasuj kursor do rozdzielczości obrazu |
| `Diagnostics` | `0` | Log frame timing and render sizes | Zapisuj czasy klatek i wymiary obrazu |

## Video

| Key | Default | English | Polski |
| --- | --- | --- | --- |
| `Gamma` | `default` | Brightness 0–1, normal 0.5 | Jasność 0–1, zwykła 0.5 |

## Startup

| Key | Default | English | Polski |
| --- | --- | --- | --- |
| `SkipIntro` | `0` | Skip studio logos | Pomiń logotypy przy starcie |
| `ShortHostTimeout` | `1` | Shorten the host wait from 20 s to 1 s | Skróć oczekiwanie na hosta z 20 s do 1 s |
| `SkipEmptyControllerSearch` | `1` | Skip DirectInput search if no matching device is detected | Pomiń wyszukiwanie DirectInput, gdy brak odpowiedniego urządzenia |
| `PreloadArchives` | `1` | Warm the file cache from the second session | Wczytuj archiwa w tle od drugiego uruchomienia |

## Camera

| Key | Default | English | Polski |
| --- | --- | --- | --- |
| `ReturnDelay` | `default` | Camera return delay, 0–3600 s | Opóźnienie powrotu kamery, 0–3600 s |

## Controller

| Key | Default | English | Polski |
| --- | --- | --- | --- |
| `SwapXY` | `0` | Swap Xbox X/Y input. Prompts stay unchanged | Zamień X/Y na padzie Xbox. Ikony się nie zmienią |

## Mods

| Key | Default | English | Polski |
| --- | --- | --- | --- |
| `Enabled` | `1` | Load [mods](modding.md) and dependent built-ins | Wczytaj mody i powiązane poprawki |
| `Trace` | `0` | Log Lua targets and asset requests | Loguj skrypty i żądania zasobów |

Optional diagnostic key `DisableBuiltin` defaults to empty. Separate labels with spaces or commas. For example, `DisableBuiltin=traffic_fade` restores the original fade duration. Remove the key after testing.

Opcjonalny klucz diagnostyczny `DisableBuiltin` jest domyślnie pusty. Oddzielaj nazwy spacją lub przecinkiem. `DisableBuiltin=traffic_fade` przywraca fabryczny czas pojawiania się aut. Po teście usuń wpis.

## ToyBox

| Key | Default | English | Polski |
| --- | --- | --- | --- |
| `LimitScale` | `1` | [Editor thresholds](toybox-limits.md), 1–4 including fractions | Progi edytora, 1–4, także ułamki |

## ToyBoxes

| Key | Default | English | Polski |
| --- | --- | --- | --- |
| `Enabled` | `0` | [Toy Box Share](toyboxes.md) | Katalog importowanych światów |
| `Servers` | empty / puste | Empty for local only, otherwise space-separated HTTP(S) folders | Puste dla plików lokalnych, adresy HTTP(S) oddziel spacjami |
| `MaxToyBoxes` | `5000` | 1–20000 worlds | 1–20000 światów |
| `ServerMaxPackageMB` | `32` | 1–1024 MB per download | 1–1024 MB na paczkę |
| `ServerMirrorMB` | `1024` | 16–65536 MB for mirrors | 16–65536 MB na kopie serwerów |

## Gameplay

| Key | Default | English | Polski |
| --- | --- | --- | --- |
| `CharactersInAnyPlayset` | `0` | **M** [Visitors in story worlds and Toy Box Games](character-freedom.md) | **M** Goście w światach fabularnych i Toy Box Games |
| `UnlockSkillsKey` | `off` | F1–F12, A–Z or 1–9. Level 20 and all skills for player 1 only | F1–F12, A–Z lub 1–9. Poziom 20 i wszystkie umiejętności tylko dla gracza 1 |
| `TraceCharacterFreedom` | `0` | Trace swaps, contacts and exceptions | Loguj zmiany postaci, trafienia i wyjątki |

**Back up saves first.** Pressing the configured key saves the upgrade immediately. Setting `off` prevents further use. Unused skill resets remain available.

**Najpierw skopiuj zapisy.** Naciśnięcie wybranego klawisza od razu zapisuje ulepszenia. `off` wyłącza skrót. Niewykorzystane resety pozostają dostępne.
