# Performance and loading

[Settings](configuration.md) · [Graphics](graphics-settings.md) · [Polski](#polski)

## Measure one change

Use the same world, character, camera route, resolution and FPS cap. Keep a log for each run. With `[Display] Diagnostics=1`, switch focus after each pass to record frame times. Compare repeated runs separately from the first load after a Windows restart. Turn diagnostics off afterwards.

| Symptom | Test | What to compare |
| --- | --- | --- |
| Long pause before the first frame | Compare `[Startup] SkipEmptyControllerSearch=1` and `0` | Time to first frame and whether every controller works |
| Long wait entering a world | Leave `PreloadArchives=1` for at least two sessions | Archive counts, disk activity and time from world selection to control |
| World cannot finish loading | Try `ShortHostTimeout=0` | Restores the 20 s host deadline instead of 1 s. The actual wait can be shorter. |
| Mouse movement interrupts frames | Compare `[Display] MessageBudget=3` with `0` | Long frames and input response. Zero lets the game drain the queue. |
| Low FPS in New York | Start with native distances and `ShowWholeCity=0` | Increase one [distance](draw-distance.md) per run |
| Uneven presentation | Try `FrameLimit=60` with `VSync=auto` | Compare frame times with the normal cap. The simulation keeps its own clock. |

On one PC without a DirectInput controller, skipping an empty search reduced time to first frame from 14.0 to 3.9 seconds in one comparison. This result is hardware-specific. A real DirectInput device still needs testing. `SkipIntro=1` skips logos independently.

Preloading uses `LiteralCrab.preload.txt`, with a read budget of up to a quarter of free physical memory or 1.5 GiB, whichever is smaller. It can compete for disk access. Try `PreloadArchives=0` on a busy drive. Leave experimental `SleeplessWindow=0` while establishing a baseline. The 32-bit process still has limited address space, especially with large worlds and many private textures.

## Polski

Porównuj ten sam świat, postać, trasę kamery, rozdzielczość i limit FPS. Po każdej próbie z `[Display] Diagnostics=1` przełącz okno i skopiuj log. Oddziel pierwszy start po restarcie Windows od kolejnych prób. Potem wyłącz diagnostykę.

- Przy długim starcie porównaj `SkipEmptyControllerSearch=1` i `0` oraz sprawdź wszystkie pady. Na jednym komputerze bez pada DirectInput pierwsza klatka pojawiła się po 3,9 zamiast 14 s. To pojedynczy pomiar. Test z urządzeniem DirectInput nadal jest potrzebny. `SkipIntro=1` osobno pomija logotypy.
- Testuj `PreloadArchives=1` przez co najmniej dwie sesje. Limit odczytu to mniejsza z wartości ¼ wolnej pamięci i 1,5 GiB. Porównaj z `0` przy obciążonym dysku. Przy problemach z wejściem do świata `ShortHostTimeout=0` przywraca limit 20 s zamiast 1 s.
- Przy ruchu myszy porównaj `MessageBudget=3` i `0`. Dla nierównej płynności sprawdź `FrameLimit=60` i `VSync=auto`. Na początek zostaw `SleeplessWindow=0`, fabryczne zasięgi i `ShowWholeCity=0`. Zwiększaj po jednym parametrze. Duże światy i tekstury obciążają ograniczoną przestrzeń adresową 32-bitowej gry.
