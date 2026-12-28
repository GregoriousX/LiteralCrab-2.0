# Troubleshooting

[README](../README.md) · [Settings](configuration.md) · [Polski](#polski)

Copy `LiteralCrab.log` before restarting. Each launch replaces it. Close the game before editing any INI. Back up the entire save folder before testing changes to characters, progression or worlds. Keep the copy outside the game and mod folders.

## Identify the failure

| Symptom | First check | Next test |
| --- | --- | --- |
| No fresh log | Confirm the game you launched has `LiteralCrab.asi` and a 32-bit ASI loader beside its EXE. Check file extensions. | Check folder write access and whether another loader is already installed. |
| Log stops before `READY` | Read the first version line and the last error. | Compare with the [installation layout](../README.md#install). Keep original game libraries intact. |
| `READY` appears but one feature fails | Search for its name, `REFUSED`, `REJECTED` or `unavailable`. | Check [dependencies](configuration.md). A signature mismatch can disable one patch. |
| Startup crash | Preserve the log and previous configuration. | Move only `LiteralCrab.asi` outside the folder and compare startup. Avoid saving over a world that depends on a missing mod. |
| Missing mod | Look for `mods/<folder>/mod.ini` and check `user.ini` for overrides. | Try the [meter example](modding.md). Check for an extra directory after extracting a ZIP. |
| Character missing | Search for the internal name and the first rejection. | Check [figure errors](custom-characters-reference.md#log-messages). A bad portrait can reject the entire figure. |
| Wrong controls or cursor | Try `SkipEmptyControllerSearch=0` for a missing legacy controller. | For the mouse, enable `ScaleMouse` and compare window and render sizes. |
| Missing world | Check `[ToyBoxes] Enabled=1` and companion files. | Try one [local package](toyboxes.md) with `Servers` empty. Keep the original save untouched. |
| Stutter or low FPS | Restore native distance settings and close other display overrides. | Compare the same route with [one change at a time](performance.md). |

## Collect a useful report

1. Note the build from the log, the game edition, active mods, changed settings and the last working version.
2. Enable one relevant switch. Use `[Display] Diagnostics=1` for rendering, `[Mods] Trace=1` for scripts or files, or `[Gameplay] TraceCharacterFreedom=1` for swaps and combat.
3. Reproduce once. For display diagnostics, switch focus once. Save the log and turn tracing off.
4. In a [bug report](https://github.com/GregoriousX/LiteralCrab-2.0/issues), include steps, expected and actual results, frequency and a short log excerpt. For a character, include the world, source and action. For a display issue, include mode, resolution and refresh rate.
5. Remove usernames, local paths, private URLs, server addresses and secrets. Keep saves, game archives and exported assets private.

## Polski

Przed restartem skopiuj `LiteralCrab.log`. Każdy start zastępuje log. Zmieniaj INI przy zamkniętej grze. Przed testami postępów, postaci i światów skopiuj cały folder zapisów poza katalog gry i modów.

- **Brak logu lub `READY`.** Sprawdź [układ plików](../README.md#install), rozszerzenia, możliwość zapisu i 32-bitowy loader ASI. Przy awarii porównaj start po przeniesieniu samego ASI poza grę. Nie nadpisuj świata zależnego od brakującego moda.
- **Nie działa jedna funkcja.** Wyszukaj jej nazwę, `REFUSED`, `REJECTED` lub `unavailable`. Sprawdź [zależności](configuration.md), `mods/<folder>/mod.ini` i nadpisania w `user.ini`. Przy odrzuceniu postaci sprawdź także ikonę.
- **Pad, mysz lub wydajność.** Przy starszym padzie spróbuj `SkipEmptyControllerSearch=0`. Sprawdź `ScaleMouse` i rozdzielczość. Porównuj tę samą trasę przy domyślnych zasięgach.
- **Brak świata.** Sprawdź `[ToyBoxes] Enabled=1`, pliki towarzyszące i jedną lokalną paczkę z pustym `Servers`.

Do [zgłoszenia](https://github.com/GregoriousX/LiteralCrab-2.0/issues) dołącz wersję, aktywne mody, zmienione ustawienia, kroki, oczekiwany i faktyczny wynik oraz częstość błędu. Dla obrazu włącz `[Display] Diagnostics=1` i przełącz okno, dla skryptów `[Mods] Trace=1`, dla walki `[Gameplay] TraceCharacterFreedom=1`. Po próbie wyłącz diagnostykę. Udostępnij tylko potrzebny fragment logu bez nazw użytkowników, ścieżek, adresów serwerów i danych poufnych. Nie publikuj zapisów ani plików gry.
