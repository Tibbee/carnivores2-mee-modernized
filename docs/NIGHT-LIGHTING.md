# Moonlit night lighting (OpenGL)

Moonlit night lighting and flashlight restoration apply in OpenGL builds from
`v1.1.9.2+`, and the tunable night-vision phosphor pass applies from
`v1.1.9.3+`.

The goal is a dark moonlit hunt where terrain silhouettes stay readable, while
either a flashlight or night vision makes a real difference when spotting animals,
checking brush, and lining up shots. Dawn, daylight, Software rendering, saved
profiles, prices, and creature sensing are unaffected by these visual options.

## Moonlit night settings

Put these keys in `config.cfg`, not `_MENU.TXT` or `_RES.TXT`:

```text
night_world_brightness 22
night_desaturation 85
night_sky_brightness 60
night_moon_brightness 128
night_moon_glow_strength 100
```

| Key | Default | Accepted values |
|---|---:|---|
| `night_world_brightness` | 22 | 5-100 percent of the pre-night world colour |
| `night_desaturation` | 85 | 0-100 percent colour desaturation |
| `night_sky_brightness` | 60 | 5-100 percent of the authored sky texture brightness |
| `night_moon_brightness` | 128 | 0-1000 percent moon-disc RGB gain (`100` = original, `0` hides disc while halo remains) |
| `night_moon_glow_strength` | 100 | 0-1000 percent moon-halo strength (`100` = default glow, `0` hides halo while disc remains) |

All five take whole integers. Invalid or out-of-range values are logged and
ignored without overwriting valid defaults, and existing `config.cfg` files keep
working without forcing missing keys onto disk.

OpenGL now uses Moonlit as its single night look rather than switching between
multiple styles. The older `night_lighting` key is ignored (with a harmless log
note) whether set to `0` or `1`, so existing configs do not break.

## Night vision phosphor pass

Night vision runs as a fullscreen presentation pass over the composed frame
instead of the old additive green wash. Adding flat green on top of every pixel
washed shadows out to mid-green, clipped bright skies, and turned saturated
world colours into muddy patches.

The phosphor pass converts the frame to luminance, applies gain, rolls bright
highlights off through a soft shoulder instead of clipping, lifts shadow detail
with gamma, maps dark-to-bright intensities along a phosphor tint ramp, adds
halation glow around bright highlights, and optionally applies sensor grain,
vignette, and scanlines. Pure black input stays black (`shaders/night_vision.frag`
and `Hunt/Core/NightVision.h` hold the shader and tested reference maths).

You can edit these nine keys in `config.cfg` (changes apply on the next hunt),
or adjust them live inside the `F10` workbench's **Night** tab and save them
from there:

```text
night_vision_gain 100
night_vision_lift 60
night_vision_bloom 30
night_vision_grain 10
night_vision_vignette 45
night_vision_scanlines 0
night_vision_red 0.20
night_vision_green 1.00
night_vision_blue 0.36
```

| Key | Default | Accepted values |
|---|---:|---|
| `night_vision_gain` | 100 | 100-800 percent luminance gain (`100` leaves brightness unchanged) |
| `night_vision_lift` | 60 | 0-100 shadow lift (gamma exponent is `1 - lift/200`) |
| `night_vision_bloom` | 30 | 0-100 halation glow around highlights |
| `night_vision_grain` | 10 | 0-100 multiplicative sensor grain (black stays black) |
| `night_vision_vignette` | 45 | 0-100 edge darkening |
| `night_vision_scanlines` | 0 | 0-100 alternating scanline darkening |
| `night_vision_red` | 0.20 | 0.0-1.0 linear phosphor red channel |
| `night_vision_green` | 1.00 | 0.0-1.0 linear phosphor green channel |
| `night_vision_blue` | 0.36 | 0.0-1.0 linear phosphor blue channel |

In the `F10` **Night** tab, the three colour channels appear as one **Phosphor
tint** colour picker (`ColorEdit3`). That colour sets the bright end of the tube,
while the dark floor automatically tracks at 9 percent of the same colour so
shadows and highlights share one consistent hue. Defaults match the stock green
tube; for other looks, try `1.00 0.60 0.00` (amber), `1.00 1.00 1.00`
(white/neutral), or `0.80 0.10 0.00` (dim tactical red).

Night vision bypasses the Moonlit darkening pass so it grades the full un-dimmed
scene, making `night_vision_gain` a look control rather than something you need
just to undo night dimming. The `F10` workbench draws after night vision so its
own controls stay crisp and ungraded. Software mode (`v_soft.ren`) keeps the
classic load-time green picture tinting, whereas OpenGL skips load-time tinting
to avoid double-tinting the screen.

If `shaders/night_vision.*` fails to load, OpenGL logs the error and falls back
to the legacy green overlay for that session so night vision never silently
stops working.

## Flashlight colour restoration

Terrain, water, dinosaurs, and scenery retain their pre-night lit colour until
Moonlit grading runs, then blend back toward natural colour wherever the
flashlight beam hits:

`restoration = clamp(intensity * cone * squared_distance_falloff, 0, 1)`

Inside the hot spot, natural brightness and colour come back cleanly before
fading smoothly toward the outer cone angle and range limit, followed by the
warm beam boost (rolled off to avoid clipping). The flashlight does not fake
daytime sunlight, erase fog, or cast dynamic shadows. See
[debugging and config](DEBUGGING.md) for the beam keys (`flashlight_range`,
`flashlight_inner_angle`, `flashlight_outer_angle`, `flashlight_intensity`, and
`flashlight_tint_*`).

## HUD, held equipment, and sky details

Held weapons, binoculars, the area map, and the compass/wind indicator share a
consistent visibility policy during Moonlit nights:

| Active equipment | Brightness | Colour saturation |
|---|---|---|
| Neither | Configured `night_world_brightness` | Configured `night_desaturation` |
| Flashlight on | Full pre-night brightness | Original colour |
| Night vision on | Full pre-night brightness | Keeps night desaturation; graded afterward by the phosphor pass |
| Both on | Same as night vision | Same as night vision (NV takes priority) |

The flashlight only illuminates your gun and HUD when it was equipped before the
hunt, is switched on with nonzero intensity, and the hunter is alive. Dying turns
it off immediately (including during kill animations), and you cannot switch it
back on while dead. Unlike world geometry, held gear uses the active toggle
state rather than testing beam cone geometry, and receives no extra warm spotlight
bloom.

To keep essential HUD text readable without equipment, health readouts, control
hints, and exit/pause cards keep at least 55 percent of their pre-night
brightness (still desaturated), and the aiming cross stays visible as a dim
light mark at night while keeping its crisp black look during the day and dawn.
Transparent pixels are checked before night grading runs so dark UI borders stay
visible instead of vanishing.

In the sky, Moonlit nights dim and desaturate clouds across a subtle gradient
from full horizon brightness down to `0.72` at the zenith, keep the 35 percent
night sky fog blend without daytime golden scatter warming, and draw the moon
disc (`200` base opacity) and cooler halo (`0.10` base strength) independently
of `night_world_brightness`. Clouds, global fog, underwater depth, and the
`sun_disc_opacity` slider attenuate the moon disc alpha without touching halo
strength, while `night_moon_glow_strength` scales only the halo (`0` turns off
just the glow).

## Checking changes in-game

Always deploy `v_gl.ren` and the full `shaders/` folder together, and test edits
in a disposable installation:

- Check open ground, dense vegetation, dinosaur silhouettes, and water at night.
- Test the flashlight off/on across near/far distances, cone edges, and zero
  intensity, then confirm dying shuts both the world beam and weapon lighting off
  and leaves the flashlight off on the next hunt.
- Test night vision alone and alongside the flashlight, pushing
  `night_vision_gain` and `night_vision_lift` to confirm dark ground stays dark
  while bright sky, moon, and muzzle flashes roll off smoothly instead of
  clipping. Check bloom, grain, scanlines, vignette corners, and verify the `F10`
  workbench stays ungraded.
- Walk through pocket fog, dive underwater, test `night_moon_glow_strength` (`0`,
  `100`, `200`) and `night_moon_brightness` (`100`, `128`, `200`), and verify
  dawn and daytime hunts show zero spillover.

See [building and deployment](BUILDING.md) for presets and deployment scripts.
