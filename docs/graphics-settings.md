# Graphics settings

This guide covers LiteralCrab 2.0 for **Disney Infinity 2.0 Gold Edition on Windows**. Edit `LiteralCrab.ini` beside the ASI while the game is closed. Restart after changing it. Use `1` for enabled and `0` for disabled switches.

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
```

Parked cars are placed from traffic markers out to 200 m. `ParkedCarDistance` multiplies that (`2` = 400 m, as on PS4 and Xbox One), up to `3`, and needs `[Mods] Enabled=1`. **Experimental:** in one A/B test, Crystal McQueen could not drive in Avengers and the next character swap crashed while parked cars and props were both doubled; with both native it worked. The two halves were split into separate options to find which one is responsible. Moving traffic is unchanged, because cars stop updating beyond 170 m on PC.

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

## Screenshots and troubleshooting

Use borderless or windowed mode with `KeepVisibleOnFocusLoss=1` for Windows screenshot tools. DI2 has no separate `ScreenshotHotkeys` INI option.

For display problems, enable `[Display] Diagnostics=1`, reproduce the issue, then switch focus once. `LiteralCrab.log` records frame-time summaries and a limited set of render-size measurements. Keep it before starting the game again; each launch replaces it. Turn diagnostics off for normal play.

If a resolution is missing, check that your driver reports it. If the picture is soft, check the in-game resolution. If the UI or mouse is stretched, check `FixUIAspect` and `ScaleMouse`. A different display mod altering the same functions may conflict with LiteralCrab.
