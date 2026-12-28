# Graphics settings

This guide covers LiteralCrab 2.0 for **Disney Infinity 2.0 Gold Edition on Windows**. Edit `LiteralCrab.ini` beside the ASI while the game is closed. Restart after changing it. Use `1` for enabled and `0` for disabled switches.

## Starting points

- **Default desktop setup.** Borderless, 120 FPS, automatic VSync. Choose the render resolution in the game menu.
- **Lower GPU load.** Try `FrameLimit=60` with native distances. If FPS still drops in New York, check `ShowWholeCity=0` before changing resolution.
- **Ultrawide.** Keep `FixFOV=1`, `FixUIAspect=1` and `ScaleMouse=1`. Check the pointer at both edges of a menu.

See [all INI keys](configuration.md) and [loading and frame-time tests](performance.md).

**Polski.** Zacznij od trybu bez ramek, 120 FPS i automatycznego VSync. Dla niższego obciążenia sprawdź `FrameLimit=60`, fabryczne zasięgi i `ShowWholeCity=0`. Na szerokim monitorze zostaw `FixFOV=1`, `FixUIAspect=1` i `ScaleMouse=1`. Ustaw rozdzielczość w grze i sprawdź kursor przy krawędziach menu.

## Default display configuration

```ini
[Display]
Mode=borderless
AltEnter=1
RememberMode=1
KeepVisibleOnFocusLoss=1
UnlockResolutions=1
FixFOV=1
FixUIAspect=1
FrameLimit=120
VSync=auto
DetailDistance=default
ShowWholeCity=0
PropDistance=default
TrafficDistance=default
ParkedCarDistance=default
MessageBudget=3
SleeplessWindow=0
ScaleMouse=1
Diagnostics=0

[Video]
Gamma=default
```

## Window modes

| Setting | Default | What it does |
| --- | --- | --- |
| `Mode` | `borderless` | `borderless` fills the current monitor; `windowed` has a border and title bar; `fullscreen` uses exclusive fullscreen. |
| `AltEnter` | `1` | Alt+Enter switches between borderless and windowed modes. Exclusive fullscreen keeps the game's own hotkey handling. |
| `RememberMode` | `1` | Saves the mode selected with Alt+Enter for the next launch. |
| `KeepVisibleOnFocusLoss` | `1` | Keeps the picture visible when another app takes focus. The game still pauses normally. |

Use borderless for convenient Alt+Tab and screenshot capture. Select exclusive fullscreen through the INI and restart; switching out of exclusive fullscreen also requires a restart. A deliberate minimize action remains available.

Windows display scaling is accounted for automatically. There is no separate DPI setting in the INI.

## Resolution, ultrawide and HUD

Choose the rendering resolution in the **game's video options**. LiteralCrab has no separate width or height keys.

| Setting | Default | What it does |
| --- | --- | --- |
| `UnlockResolutions` | `1` | Adds resolutions reported by the display driver, including supported 4K, ultrawide and portrait modes. |
| `FixFOV` | `1` | Preserves the native 16:9 view: wider screens gain horizontal view, narrower screens gain vertical view. |
| `FixUIAspect` | `1` | Keeps full-screen menus and the HUD in a centered 16:9 area. |
| `ScaleMouse` | `1` | Corrects mouse coordinates when the window size differs from the rendering resolution. |

For the sharpest picture, choose a rendering resolution matching your monitor. Borderless fills the monitor even if a lower resolution is selected, stretching that lower-resolution image. Field-of-view correction fixes proportions, not image detail.

Keep `FixFOV`, `FixUIAspect` and `ScaleMouse` enabled for ultrawide use. The centered HUD is intentional. Split-screen cameras still use the full frame's aspect ratio, so unusual split-screen layouts may need further work.

## FPS limit and VSync

`FrameLimit` accepts **15–1000 FPS**, or **`0` for uncapped output**. It is a ceiling; hardware, scene complexity, VSync and driver limits can produce a lower rate. The limit does not change simulation speed or make cinematics run faster.

| `VSync` value | Behavior |
| --- | --- |
| `auto` | Disables VSync when uncapped or when the cap reaches the detected monitor refresh rate. Otherwise it retains the game's requested synchronization behavior. |
| `on` | Synchronizes presentation to the display. |
| `off` | Disables presentation synchronization; screen tearing is possible. |

Examples for the existing `[Display]` section:

| Goal | `FrameLimit` | `VSync` |
| --- | --- | --- |
| 60 FPS cap with synchronization | `60` | `on` |
| Default 120 FPS cap | `120` | `auto` |
| 144, 165 or 240 FPS cap | `144`, `165` or `240` | `off` |
| Uncapped output | `0` | `off` |

Very high uncapped rates can stutter because of the game's timing granularity. If pacing is uneven, try a sustainable cap such as 60 or 120. Driver-level caps and VSync overrides can change the result.

## Hitches while moving the mouse

```ini
[Display]
MessageBudget=3
```

Before each frame the game handles waiting window messages until none are left. While the mouse moves, new ones can arrive as fast as the game handles them, and no picture is drawn in the meantime. Measured hitches lasted about 20 to 380 ms at an otherwise steady 118 FPS. `MessageBudget` ends that work after about 3 ms per frame. The remaining messages stay in order and are handled in the next frame. Range 0 to 50, `0` restores the original loop.

**Polski:** Gra przed każdą klatką obsługuje komunikaty Windows, aż kolejka będzie pusta. Podczas ruchu myszą mogło to zatrzymać obraz nawet na 0,4 s. `MessageBudget=3` ogranicza tę pracę do ok. 3 ms na klatkę, a pozostałe komunikaty czekają na następną. `0` przywraca oryginalne działanie.

### Sleepless window thread

```ini
[Display]
SleeplessWindow=0
```

When no window message is waiting, the game sleeps for 1 ms before the frame. `1` skips that sleep once per drawn frame, similar to the "Sleepless Window Thread" option of Special K. Without new frames the original sleep stays, so a minimized game does not use a full CPU core. The window thread normally waits for the render thread anyway, so expect at most a small effect. There is no matching render thread option: its loop only yields with `Sleep(0)`.

**Polski:** `SleeplessWindow=1` pomija uśpienie na 1 ms przed klatką, podobnie jak „Sleepless Window Thread” w Special K. Efekt powinien być niewielki, bo wątek okna i tak zwykle czeka na wątek renderowania.

## Brightness

Set `[Video] Gamma` to **`default`** or a number from **`0` to `1`**:

- `default` leaves the game's saved brightness alone.
- `0.5` is the normal picture.
- Lower values darken the picture; higher values brighten it.

```ini
[Video]
Gamma=0.6
```

The setting uses the game's color-correction curve. Startup and autosave screens do not use that curve. A numeric value is written to the game's saved brightness, so returning to `default` stops forcing the value but does not undo the saved adjustment. Set `0.5` to restore the normal picture.

## Anti-aliasing and post-processing

Use the game's own video menu for **FXAA, motion blur, bloom and depth of field**. These are separate from LiteralCrab's INI settings.

| Option | Visual effect |
| --- | --- |
| FXAA | Smooths visible jagged edges with a post-process filter; it can soften fine detail. |
| Motion blur | Adds blur during movement and camera turns. |
| Bloom | Adds glow around bright lights and highlights. |
| Depth of field | Blurs areas outside the scene's chosen focus distance. |

LiteralCrab 2.0 does not provide `[PostProcessing]` overrides or a separate anti-aliasing mode. DI1 configuration keys for those features do not apply to this mod.

## Whole city view

```ini
[Display]
ShowWholeCity=0
```

The New York maps of the Avengers and Spider-Man playsets are split into visibility regions, and the PC release draws only the blocks visible from the camera's region, so buildings, trees and cars appear near the end of each street. `1` draws every region on a single screen, as the PS4 and Xbox One Avengers release does. It requires `[Mods] Enabled=1`, lowers FPS, and leaves split screen and other worlds unchanged. Distant haze is the map's own fog and stays.

## Prop distance

```ini
[Display]
PropDistance=default
```

Street lamps, benches, fire hydrants, phone booths, mailboxes and newspaper boxes are not part of the map: the game creates them only within about 88 m of the camera and removes them beyond about 89 m. `PropDistance` multiplies that distance: `2` creates props out to about 177 m, up to `3`. More props mean more objects and physics, so FPS drops.

```ini
[Display]
ParkedCarDistance=default
TrafficDistance=default
```

Both options extend street traffic in the Avengers and Spider-Man cities and need `[Mods] Enabled=1`. They are experimental and off by default. `ParkedCarDistance` multiplies the 80-200 m placement range of parked cars: `1.5` gives 120-300 m, the maximum is `3`. `TrafficDistance` does the same for moving cars, normally placed at 80-150 m: `1.5` gives 120-225 m, the maximum is `2`. The number of cars does not change, so the same cars cover a larger area. Affected cars fade in over 0.25 seconds. Playable car characters keep their own settings.

## Detail distance

```ini
[Display]
DetailDistance=default
```

The game hides small objects in the main view once they cover less than about a 5-pixel radius at 1280x720 (and fades them in up to 10 pixels), whatever the real screen resolution. This is one source of distant pop-in of small props and details, in New York and elsewhere. `DetailDistance` is a multiplier: `2` keeps those objects drawn twice as far, up to `8`. `default` (or `1`) changes nothing.

Higher values draw more objects each frame, which costs CPU and GPU time; start with `2`. Shadow cascades, the far plane, fog, model level-of-detail swaps and character/actor shutdown distances are not changed, so whole buildings that are already visible look the same. See [Draw distance research](draw-distance.md) for what limits each kind of distance.

## Camera return delay

```ini
[Camera]
ReturnDelay=default
```

`default` keeps each camera's native timing. A number sets the wait after rotating the view, in seconds, for every camera: `0` returns immediately, `5` waits five seconds, up to `3600`.

## Slow start with some USB devices

```ini
[Startup]
SkipEmptyControllerSearch=1
```

The window could stay black for ten seconds or more at every start. The game asks Windows for older DirectInput controllers once at startup. Windows then asks every USB input device for its name, and a headset, sound card or keyboard that does not answer can hold this up for several seconds. On one test PC the same request took 10.1 seconds and found nothing.

With `1`, the mod first looks at the device types Windows already knows. Without a DirectInput gamepad, joystick or wheel among them, the search is left out. With one attached, the game searches as usual. Xbox-compatible controllers are read through XInput and work either way. On the same PC the first frame then appeared 3.9 seconds after launch instead of 14.0, and keyboard, mouse and an Xbox-compatible controller worked. The option is on by default since 0.9.38. No test with a DirectInput controller attached has been made. If yours is not found, set `0`.

## World loading

```ini
[Startup]
PreloadArchives=1
```

The first world loading after a Windows start is slower because the game opens many small archives one at a time from the disk. The mod remembers the names of archives the game opens in `LiteralCrab.preload.txt` beside the ASI. At the next start it reads them in the background once the game starts drawing, so Windows already holds them in its file cache when you enter a world. It has no effect in the first session, and entering a world immediately after the menu appears leaves less time for it. Reading is limited to a quarter of the free memory and at most 1.5 GB. No game file is changed. Delete the text file to start over, or set `0` to turn it off.

**Polski:** Pierwsze ładowanie świata po starcie Windows trwa dłużej, bo gra otwiera po kolei wiele małych archiwów z dysku. Mod zapamiętuje ich nazwy w `LiteralCrab.preload.txt` i przy następnym uruchomieniu wczytuje je w tle do pamięci podręcznej Windows. Działa od drugiej sesji. `PreloadArchives=0` wyłącza tę funkcję.

## Screenshots and troubleshooting

Use borderless or windowed mode with `KeepVisibleOnFocusLoss=1` for Windows screenshot tools. DI2 has no separate `ScreenshotHotkeys` INI option.

For display problems, enable `[Display] Diagnostics=1`, reproduce the issue, then switch focus once. `LiteralCrab.log` records frame-time summaries and a limited set of render-size measurements. Keep it before starting the game again; each launch replaces it. Turn diagnostics off for normal play.

If a resolution is missing, check that your driver reports it. If the picture is soft, check the in-game resolution. If the UI or mouse is stretched, check `FixUIAspect` and `ScaleMouse`. A different display mod altering the same functions may conflict with LiteralCrab.
