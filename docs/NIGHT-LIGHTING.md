# Moonlit night lighting (OpenGL)

Applies to OpenGL builds (`v1.1.9.2+` for Moonlit night lighting and flashlight
restoration; `v1.1.9.3+` for the tunable night-vision phosphor pass).

The goal is a dark moonlit wilderness: silhouettes and broad terrain remain
readable, but the flashlight or night vision is useful for identifying animals,
inspecting vegetation and aiming. It is not intended to make navigation
pitch-black.

## Settings

These belong in `config.cfg`, not `_MENU.TXT` or `_RES.TXT`.

```text
night_world_brightness 22
night_desaturation 85
night_sky_brightness 60
night_moon_brightness 128
night_moon_glow_strength 100
```

| Key | Default | Accepted values |
|---|---:|---|
| `night_world_brightness` | 22 | 5-100 percent of the pre-night world shader color |
| `night_desaturation` | 85 | 0-100 percent desaturation |
| `night_sky_brightness` | 60 | 5-100 percent of the authored sky texture color |
| `night_moon_brightness` | 128 | 0-1000 percent moon-disc RGB gain; 100 = original, 0 = disc off (halo remains) |
| `night_moon_glow_strength` | 100 | 0-1000 percent moon-halo strength; 100 = existing glow, 0 = halo off (disc remains) |

The values are whole integers. Invalid or oversized values are logged and
ignored without erasing an earlier valid setting. Missing keys use compiled
defaults; installing a new binary does not rewrite an existing config.

Only OpenGL consumes these rendering settings. Software rendering, dawn/day,
profile layouts, equipment prices and dinosaur perception are unchanged.

There is one OpenGL night look: Moonlit. Tune the settings above rather than
choosing between rendering styles. The obsolete `night_lighting` key is
ignored (with a log message) whether it is `0` or `1`, so existing configs do
not need to be rewritten.

## Night vision

Night vision is one fullscreen presentation pass over the composed frame, not
an additive green rectangle. The old rectangle added a fixed amount of green to
every pixel, so the darkest shadow started at a mid-green and bright areas
clipped; the image lost its contrast, and because the world kept its full colour
under the wash, saturated surfaces read as muddy patches.

The pass converts the frame to luminance, applies a gain, a soft shoulder that
rolls highlights instead of clipping them, and a shadow-lift gamma, then tints
along a dark-tube to phosphor ramp, adds halation around above-shoulder pixels,
and finishes with grain, a vignette and optional raster lines. Black input stays
black. `Hunt/Core/NightVision.h` is the tested reference for the level and tint
maths; `shaders/night_vision.frag` is the look itself.

The keys are `config.cfg` scalars, whole integers. A hand-edited config is read
at load, so restart the hunt. The same nine settings are live in the F10
workbench's Night tab (the tint as a colour picker): edits apply to the running
hunt immediately, and
**Save to config.cfg** writes them through these keys with the usual backup
and byte-preserving merge.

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
| `night_vision_gain` | 100 | 100-800 percent of scene luminance; 100 leaves it unchanged |
| `night_vision_lift` | 60 | 0-100 shadow lift; the gamma exponent is `1 - lift/200` |
| `night_vision_bloom` | 30 | 0-100 halation strength around highlights |
| `night_vision_grain` | 10 | 0-100 sensor noise; multiplicative, so black stays black |
| `night_vision_vignette` | 45 | 0-100 edge darkening |
| `night_vision_scanlines` | 0 | 0-100 raster-row darkening |
| `night_vision_red` | 0.20 | 0.0-1.0 linear phosphor red channel |
| `night_vision_green` | 1.00 | 0.0-1.0 linear phosphor green channel |
| `night_vision_blue` | 0.36 | 0.0-1.0 linear phosphor blue channel |

The F10 Night tab exposes the same three channels as one **Phosphor tint**
colour picker (`ColorEdit3`); saving writes the three float keys with full
precision so a picked value round-trips exactly. The colour is the bright end of
the tube ramp; the dark end is the same colour at 9 percent, so a single hue
choice tints shadows and highlights consistently. The defaults are the stock
green tube. Amber goggles are `1.00 0.60 0.00`, a white/neutral tube
`1.00 1.00 1.00`, and a dim red tube `0.80 0.10 0.00`.

Night vision still bypasses the Moonlit world/sky grade, so the pass grades the
un-darkened scene and `night_vision_gain` is a look control rather than the
usual way to reach a dark night. The workbench UI is drawn after the pass and
stays ungraded. In the software renderer only, pictures are still folded to
green at load time (`conv_xGx`); the OpenGL build no longer does that, because
load-time tinting used to depend on when a picture was loaded and would be
graded a second time here.

If `shaders/night_vision.*` fail to load, the renderer logs the error and keeps
the old additive rectangle for that session, so a missing shader cannot silently
remove the accessory.

## Flashlight restoration

Terrain, water, dinosaurs and scenery retain their color after normal
lighting/fog but before night grading. Moonlit applies the darker grade, then
blends back toward that retained color according to the beam:

`restoration = clamp(intensity * cone * squared_distance_falloff, 0, 1)`

Strong illumination restores brightness and natural color; restoration fades
at the edge and with distance. At zero intensity, outside the cone or at/beyond
the configured range, restoration is zero. The existing warm beam contribution
is then applied, with its previous headroom roll-off and black-surface floor.

This does not restore daytime light maps, remove fog, create shadows or introduce
new geometry illumination. The beam shape/range/intensity settings remain the
existing ones. See [debugging/config](DEBUGGING.md).

## In-game UI and held models

Moonlit nights use a shared equipment-visibility rule for the map, compass,
wind indicator and near-models (weapon, binoculars and their related passes):

| Active equipment | Brightness | Saturation |
|---|---|---|
| Neither | World brightness setting | Night desaturation setting |
| Flashlight | Pre-night brightness | Original color |
| Night vision | Pre-night brightness | Retain night desaturation; the fullscreen pass grades afterwards |
| Both | Same as night vision | Same as night vision (NV takes priority) |

The flashlight must be purchased, on, have nonzero intensity and belong to a
living hunter. Death switches it off immediately, including dinosaur kill
animations, and the flashlight key cannot turn it back on while dead.
Night vision is unchanged. UI/held-model
restoration follows that effective toggle state, not cone/range geometry. It
adds no warm beam boost to the weapon. Diffuse, cutout, transparent, reflection
and specular passes share the policy. World surfaces retain the original
localized beam; world/sky NV behavior remains the accepted previous behavior.

Health and control messages get a minimum 55-percent pre-night brightness
multiplier, still desaturated, without equipment. Exit/pause cards have their
confirmation lettering baked into the artwork, so the WHOLE card gets this
floor. Other art, including the map, uses the configured world multiplier.
The scope/aiming cross becomes a dim light mark in Moonlit night only; its
daytime black appearance and geometry are retained.

Readability uses at most 16 clipped top-down rectangles during the existing
UI draw. Overflow makes the overlay readable instead of dropping controls.
Bounds reset each frame; no second fullscreen pass, mask texture or CPU
modification of the HUD image is needed. Transparent pixels are tested BEFORE
grading, so dim opaque borders do not disappear.

Day and dawn have no new equipment-dependent UI rules and require no new config
keys.

## Sky, moon and night vision

The night sky texture is desaturated/dimmed separately, with a world-anchored
gradient from 1.0 at the horizon to 0.72 at the zenith. Sky fog uses the same
brightness/desaturation grade as the world, once per fog source, retaining the
existing 35-percent night fog blend. Golden terrain scatter/fog warming is
disabled in Moonlit night. The moon disc/halo keep their separate rendering.

Night vision bypasses the extra WORLD grade and new sky treatment, so the
fullscreen night-vision pass grades the un-darkened scene. In-game UI/held
models follow the rule above; the standalone menu is unaffected. Night vision
copies the composed framebuffer once per displayed frame while it is on (a GPU
blit, no CPU readback), but adds no render target and no PerFrame UBO layout
change. See [Night vision](#night-vision).

The sun/moon halo uses the current camera/optic projection before the sky draw;
missing or behind-camera bodies emit no halo. Night visibility starts at the
existing clear-moon value `0.32` rather than the sun's `1.0`, preventing a
bright startup flash on first look. Async cloud/fog fading still applies; day
and dawn retain their `1.0` clear-sky seed.

The moon disc does not inherit world or sky brightness/desaturation.
`night_moon_brightness` scales its RGB contribution, not opacity. The default
`128` roughly matches the earlier `200 -> 255` alpha boost; `100` uses the
original disc brightness, `200` doubles its contribution, and `1000` requests
ten times. Restart the hunt after changing `config.cfg`; missing keys use the
compiled default.

Base moon disc opacity is `200` with a cooler halo strength of `0.10`
(day/dawn remain `200` and `0.18`). Cloud visibility, global fog, underwater
depth, and the **Sun / moon disc** F10 control (`sun_disc_opacity`) attenuate
disc alpha without altering halo brightness. Uniform caches skip redundant GL
uploads when moon gain, night settings, HUD/viewmodel state, or flashlight
parameters haven't changed since the previous draw.

`night_moon_glow_strength` independently scales the cooler sky halo (`0..1000`
percent): `100` keeps the `0.10` base strength, `200` doubles it, and `0`
disables only the halo. Cloud/fog fading and halo radius/colour remain
unchanged, and the daytime sun keeps `0.18` regardless of this setting. Restart
the hunt after editing it in `config.cfg`.

Because the cloud-visibility heuristic samples the rendered sky, check cloud
edges and night-vision toggles in-game when tuning night presets.

## Testing and deployment

Deploy the matching OpenGL executable and all `shaders/` together; mixing newer
executables with older shader files is not supported.

When checking Moonlit night or night-vision edits in-game, test in a
disposable installation and verify:
- Clear ground, dense vegetation, animal silhouettes, and water.
- Flashlight off/on; center, edge, and range falloff; zero intensity.
- Night vision off/on, including night vision plus flashlight.
- Night vision gain/lift extremes: dark ground stays dark rather than lifting
  to flat green, while bright sky, moon, and muzzle flash roll off instead of
  clipping. Check bloom (`0` and `100`), grain, scanlines, vignette corners, and
  that the F10 workbench stays ungraded.
- Dying with the flashlight on: the beam and flashlight-driven UI restoration
  stop immediately, pressing the flashlight key during the kill animation does
  not relight it, and the next hunt starts with the flashlight off.
- Fog entry/exit, cloud edges, moon visibility, and underwater views.
- `night_moon_glow_strength` at `0`, `100`, and `200` (halo changes while disc
  and daytime sun glow stay unchanged) and `night_moon_brightness` at `100`,
  `128`, and `200` (no leakage when switching to day).
- Map/exit/pause cards, compass/wind indicator, weapon body/highlights, and
  aiming-mark visibility, including toggling equipment while an overlay is open.
- Dawn/day appearance, HUD readability, and zero-intensity behaviour.

See [building and deployment](BUILDING.md) for build presets and deploy steps.
