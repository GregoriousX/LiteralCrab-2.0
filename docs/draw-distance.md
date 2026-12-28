# Draw distance research

What limits how far you can see in Disney Infinity 2.0 Gold Edition (PC), checked against the shipped `DisneyInfinity2.exe` and the installed world files of the two New York maps: Avengers (`worlds/avg_nycity.zip`) and Spider-Man (`worlds/spd_newyork.zip`).

For setup, see [graphics settings](graphics-settings.md#whole-city-view) and the [INI reference](configuration.md#display). `ShowWholeCity` and both traffic options require `[Mods] Enabled=1`. `DetailDistance` and `PropDistance` work independently. In 0.9.44 a failed constructor patch leaves the live prop manager at native distances.

## Summary

| Lever | What it controls | Value in New York | Can LiteralCrab change it safely? |
| --- | --- | --- | --- |
| **Visibility regions** | Draws only the city blocks listed as visible from the camera's region; everything else is skipped | Avengers: 280 `VIS_Region*` / 130 `VIS_Building*` cells; Spider-Man: `VizRegion_Low/High/Building` cells | **Yes: `[Display] ShowWholeCity`** (off by default) |
| **Street props (expendables)** | Lamps, benches, hydrants, phone booths, mailboxes and news boxes are created near the camera | about 88 m (squared 7800), removed beyond about 89 m | **Yes: `[Display] PropDistance`** (off by default) |
| **Parked cars (traffic)** | Placed from traffic markers | 80–200 m, removed beyond 200–215 m | Experimental: `[Display] ParkedCarDistance`, via zone data |
| **Moving cars (traffic)** | Placement, recycling and AI shutdown for street traffic | 80–150 m in view, recycled at 150–165 m, shutdown at 170 m | Experimental `[Display] TrafficDistance` |
| Contribution (small-object) culling | Hides objects that are only a few pixels wide | 5 px pop, 10 px fade radius at 1280x720 | **Yes: `[Display] DetailDistance`** (off by default) |
| Camera far plane | Hard cut-off for everything | 10000 m | Not needed: the maps are far smaller |
| Per-actor distance fade (`DistanceAlphaFadeStart/End`) | Fades a few placed actors | Spider-Man: elevated trains 250–280 m, lift 160–190 m, pads 100–150 m; Avengers city mesh: only Stark Tower glass | Possible with a world-file asset mod; not built in |
| Actor shutdown (`ActorShutdownDistance`, `shutdownDistance`) | Pauses updates of actors (townspeople 100 m, many props 10–15 m) | as listed | Possible with a DNA patch; changes gameplay load, not recommended |
| Fog | Atmospheric fade, set per world in scene settings | authored | Art data only; not touched |
| Streaming | Loading of map sections | Each city is one scene file and one vertex buffer, loaded whole | Nothing to extend |

## Evidence

### Street props and parked cars (implemented)

With `ShowWholeCity` and `DetailDistance` the map geometry is already there, but many street objects are not: they are spawned actors. Street lamps, benches, hydrants and similar props are placed as `…_EXPPOP:` expendables. The expendables manager loads one only when the camera is within a squared distance of 7800 (about 88 m) and unloads it beyond 8000 (about 89 m), with twice those values during cut-scenes. Its constructor (EXE RVA `0xED71C0`) copies the two values from shared constants into the manager (`+4`, `+8`). The 8000 constant has other readers, so `PropDistance` redirects the constructor's two operands to its own values instead of changing the constants. The manager is created by the game-systems setup after the ASI loads; if it already exists, the fields are updated directly.

A read-only sample of a running Avengers session with native prop distance found 574 registered props and 16 loaded. Measured from the centre of the loaded ones, 17 lie within 88 m, 48 within 132 m and 90 within 177 m. Most props on a visible street are therefore missing until the camera gets close, which remains visible even with the longer traffic distances. The game's optional camera-frustum check for props is off, so turning the camera does not load or unload them.

Both traffic options require `[Mods] Enabled=1` and default to native distances. They patch `AVG_NYCity` and `SPD_Master` in `zonelist.lua` independently. Each skips a zone that already sets one of the values it would change. Neither increases car counts, so the same cars may be spread over a larger area.

`ParkedCarDistance=1.5` extends the placement range in view from 80–200 to 120–300 m. It scales both recycling thresholds from 200/215 to 300/322.5 m. The offscreen recycling distance follows the inner placement distance to avoid repeatedly moving a car into the same spot.

The traffic system favors nearby markers ahead of the player. A larger outer range alone can still leave distant streets empty. For either extended range, the corresponding cars now fade in over 0.25 seconds after relocation. This leaves the original placement timer intact. Use `[Mods] DisableBuiltin=traffic_fade` to compare with the original one-second fade.

`TrafficDistance=1.5` extends moving car placement in view from 80–150 to 120–225 m and recycling from 150–165 to 225–247.5 m. The maximum multiplier is 2. A checked call in the moving traffic branch of `TrafficActorVehicle::EnterNewType` increases AI shutdown from 170 to 255 m when the four zone distances match. If this call cannot be verified, the mod skips the moving car zone patch. The parked branch, shared engine constants and playable car definitions remain unchanged.


### Visibility regions (main limit; implemented)

In game, `DetailDistance=2` was confirmed active in the log but changed nothing visible: buildings, trees, lamps and cars appear only near the end of the current street. That matches the engine's region (cell) culling rather than a distance limit. Both city scene files are divided into visibility cells linked to each other (`CellLink_…`, `VisHierarchyLink_…`). Each frame the camera finds the cells containing it and adds only those cells and the cells they list as visible; objects in other cells are not considered at all.

When a level loads, the game reads `VisCullingParms` from the master zone's record in `gamedb/core/zonelist.lua` (code at EXE RVA `0x918900`; it reads `EnableOnPC` with one viewport and `EnableOnPCP2` with more) and sets a global "all cells visible" flag (RVA `0x19F3189`) to the opposite of that value. The shipped data has:

- `AVG_NYCity`: `EnableOnPC=true`, `EnableOnPCP2=true`, but `EnableOnPS4=false` and `EnableOnXB1=false` — the PS4 and Xbox One releases draw the whole Avengers city.
- Spider-Man (`SPD_NewYork`, master zone `SPD_Master`): no table, so culling stays on everywhere.

`ShowWholeCity=1` adds a built-in Lua patch to `zonelist.lua` that sets `EnableOnPC=false` for `AVG_NYCity` and `SPD_Master` only. Split screen (`EnableOnPCP2`) and every other world keep native culling. It needs `[Mods] Enabled=1`, as the patch runs through the mod loader, and logs `Mod LiteralCrab/city_view: whole city drawn…` when applied. For Avengers this is the console configuration; for Spider-Man no release shipped it, so treat it as untested. Expect lower FPS, since the whole city is submitted for culling every frame.


### Contribution culling (implemented, minor)

The visibility setup code at EXE RVA `0xBD495` builds each camera's culling state every frame. It multiplies a global factor (RVA `0x1482398`, 1.0, set to 5.0 only in split screen) by the constant `1/(1280*720)` (RVA `0x11C0194`) and reads per-frustum pop and fade radii from two static tables:

- pop radii at RVA `0x1481F6C`: `5, 5, 15, 25`
- fade radii at RVA `0x1481F5C`: `10, 5.001, 15.001, 25.001`

Entry 0 is the main view; entries 1–3 are the shadow cascades. An object whose bounding sphere covers less than the pop radius on screen is skipped, and between pop and fade it is drawn translucent. Because the radii are measured in 1280x720 pixels, the cut happens at the same screen fraction at 1080p or 4K; at higher resolutions the disappearing objects are visibly larger in real pixels.

Each table has exactly one reader in the executable (the setup code above), so writing entry 0 affects only the main-view cut. The per-object pop/fade values found in DNA (`ContribCullPopThresh` and similar, for example townspeople 10/15) are stored on objects, but the setup code builds the cull thresholds only from these tables.

`DetailDistance=N` divides both entry-0 radii by `N` (1 < N ≤ 8) once at startup, before the engine runs. Objects then stay drawn N times farther. The 2:1 fade band is kept, so the fade maths remains finite and identical in form. Install checks the code pattern, all three absolute operands and the original table contents; any difference leaves the game untouched and logs why.

### Far plane

The render setup resets near/far to 0.5 m / 10000 m for every scene (code at RVA `0x6C1E40`, values at RVA `0x18950F8`/`0x18950FC`). Only a scripted "change clip planes" node writes them otherwise; no such node name appears in the New York world data. Both cities fit easily inside 10 km, so raising the far plane would only cost depth precision.

### Per-actor fades and shutdown

`spd_newyork.ap` lists 108 placed actors; 9 have a distance fade (six elevated train sections 250→280 m, the S.H.I.E.L.D. hitching post 120→150 m, a jump pad 100→130 m, a lift 160→190 m). In `avg_nycity.oct` only the Stark Tower glass material carries fade keys. Raising these would require replacing world files through an asset mod; the benefit is limited to those few objects.

`ActorShutdownDistance` (100 m for townspeople DNA) and `shutdownDistance` (10–15 m for many placed props) suspend actor updates beyond that range. A built-in DNA patch could raise them, but that increases AI and animation work across the whole city and can change mission behaviour, so it is not offered.

### Fog and streaming

Fog distances are authored per world in scene settings (skydome packages) and are part of the look of each map. Neither New York world is split into streamed sections, so there is no streaming radius to extend.

## Resolved report: car characters with doubled distances

With `PropDistance=2`, which then also doubled parked cars, Crystal McQueen could not drive in the Avengers city (only the camera moved) and the next swap, to Francesco, crashed. With `PropDistance=default` and every other option unchanged, both drove and swapped normally. One run each; the failing run had no exception trace. A static check found no shared limit: the Avengers "Transports" agent budget (8) counts only the summoned S.H.I.E.L.D. motorcycle, skycycles and snowmobile, not traffic or car characters, and parked cars have their own density limit. The parked-car half is now the separate `ParkedCarDistance`, so each half can be tested on its own.

Version 0.9.27 gave the car reaction messages separate handlers, which removes a plausible cause of the swap crash. With 0.9.34, `PropDistance=2`, `ParkedCarDistance=1.5` and `TrafficDistance=1.5`, every car character drove normally in a player test. The original cause was never captured, so return `PropDistance` to `default` first if the problem comes back.

## Performance and risk

`DetailDistance` only lets the engine draw objects it already has loaded. Cost grows with the number of extra objects per frame: expect more CPU time in culling and draw submission and some GPU time. Start with `2`; values above `4` rarely add anything visible because the remaining objects are below one pixel. In game it made no visible difference in New York, because region culling hides those blocks first. `ShowWholeCity` is the option that matters there; its FPS cost is not measured yet. Distant blocks also stay hazy: that is the authored fog.

## Polski — podsumowanie

[Ustawienia](configuration.md#display). `ShowWholeCity` i obie opcje ruchu wymagają `[Mods] Enabled=1`. `DetailDistance` i `PropDistance` działają niezależnie. Od 0.9.44 błąd zmiany konstruktora pozostawia aktywny zasięg obiektów na fabrycznym poziomie.

Aktualizacja (0.9.34): wszystkie auta-postacie działały w teście gracza przy `PropDistance=2` oraz `ParkedCarDistance` i `TrafficDistance` ustawionych na 1.5. Pierwotnej przyczyny dawnego problemu nie udało się uchwycić.

W wersji 0.9.31 `TrafficDistance=1.5` zwiększa zasięg pojawiania się jadących aut w polu widzenia z 80–150 do 120–225 m, a próg wyłączania ich AI ze 170 do 255 m. Maksymalny mnożnik wynosi 2. Osobne `ParkedCarDistance=1.5` zwiększa zasięg zaparkowanych aut z 80–200 do 120–300 m. Obie opcje wymagają `[Mods] Enabled=1`, domyślnie są wyłączone i dotyczą Nowego Jorku w Avengers i Spider-Manie. Liczba pojazdów i ustawienia grywalnych aut pozostają bez zmian. Auta z wydłużonym zasięgiem stają się w pełni widoczne po 0,25 s od przeniesienia. Ustawienie `[Mods] DisableBuiltin=traffic_fade` przywraca fabryczną sekundę.

Aktualizacja 3: przy `PropDistance=2` (wtedy też z podwojonymi zaparkowanymi autami) Crystal McQueen nie mógł jechać w Avengers, a zmiana na Francesco wywołała awarię; przy `default` wszystko działało. Przyczyny nie znaleziono statycznie. Zaparkowane auta są teraz osobną, eksperymentalną opcją `ParkedCarDistance`, żeby sprawdzić każdą połowę osobno.


Aktualizacja 2: latarnie, ławki, hydranty i budki to nie geometria mapy, tylko obiekty „expendables” tworzone dopiero ok. 88 m od kamery. Zaparkowane auta wstawia system ruchu do 200 m. Nowa opcja `[Display] PropDistance` (domyślnie wyłączona, 2 = dwa razy dalej, maks. 3) zwiększa oba dystanse. Jadące auta zostają bez zmian, bo na PC zatrzymują się powyżej 170 m.


Aktualizacja: `DetailDistance` nic nie zmienił w grze, bo prawdziwym limitem są regiony widoczności. Miasto jest podzielone na komórki i rysowane są tylko te, które są widoczne z regionu kamery — stąd obiekty pojawiają się dopiero pod koniec ulicy. Gra ma do tego przełącznik w `zonelist.lua` (`VisCullingParms`); w Avengers na PS4 i Xbox One jest wyłączony, czyli konsole rysują całe miasto. Nowa opcja `[Display] ShowWholeCity=1` (domyślnie 0, wymaga `[Mods] Enabled=1`) robi to samo na PC dla Avengers i Spider-Mana, tylko na jednym ekranie. Kosztem jest niższe FPS. Szara mgiełka w oddali to zaprojektowana mgła i zostaje.


Sprawdziłem, co ogranicza zasięg widzenia w obu mapach Nowego Jorku. Płaszczyzna odcięcia kamery to 10 km — dużo więcej niż rozmiar miasta, a mapa ładuje się w całości (bez streamingu). Główną przyczyną znikania małych obiektów jest culling „contribution”: obiekt mniejszy niż ok. 5 px promienia (w skali 1280x720) nie jest rysowany. Nowa opcja `[Display] DetailDistance` (domyślnie wyłączona) zmniejsza ten próg dla głównego widoku, więc małe obiekty są widoczne N razy dalej (2–8). Kosztem jest więcej obiektów na klatkę, czyli niższe FPS; zacznij od `2`. Zanikanie kilku aktorów (pociągi, pady), odległość wyłączania aktorów i mgła pozostają bez zmian. Efekt w grze nie został jeszcze sprawdzony.
