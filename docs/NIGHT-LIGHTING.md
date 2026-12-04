# Moonlit night lighting (OpenGL)

The tagged v1.1.9.2 Beta source includes Moonlit night lighting and flashlight
restoration; the Beta Hotfix release note carries the beta features forward, and
the hotfix is the latest published release. This guide also covers later `main`
work, including tunable night vision, beyond the tagged source. The owner
visually accepted both the initial Moonlit preview and the deployed UI/weapon
follow-up. This records that preview scope, not package verification or every
manual regression scenario.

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

There is one OpenGL night look: Moonlit. Tune the settings above rather
than choosing between rendering styles. The obsolete `night_lighting` key is
ignored (with a log message), whether it says 0 or 1. Existing configs need not
be rewritten. The tagged `v1.1.9.2-modernized-beta-hotfix` source also ignores
the key in `Hunt/Game/ConfigFile.cpp` and logs it as obsolete. The selector
removal was built/tested and deployed as an owner-authorized Shipping preview.
The recorded owner acceptance covers the initial Moonlit and UI/weapon previews,
but no separate owner acceptance for selector removal is recorded; manual
acceptance for that change remains pending.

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

Day/dawn have no new equipment-dependent UI rules. No new config
keys are needed. This follow-up was deployed with owner approval and separately
visually accepted after testing. Detailed regression cases below remain a
checklist, not a claimed completed manual matrix.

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
existing clear-moon value 0.32 rather than the sun's 1.0, preventing the false
bright startup drop on first look. Async cloud/fog fading still applies; day/dawn
retain their 1.0 clear-sky seed. These state fixes are tested/deployed, with
owner startup/turn/zoom acceptance still pending.

The moon disc does not inherit world or sky brightness/desaturation.
`night_moon_brightness` scales its RGB contribution, not opacity. The default
128 is approximately the earlier 200 -> 255 alpha boost; 100 uses the original
disc brightness, 200 doubles its contribution and 1000 requests ten times.
Restart the hunt after changing config. Missing keys use the compiled default;
VS Code deployment appends missing defaults without replacing authored values.

The temporary alpha/halo boost has been reverted: base opacity is again 200
and the separate cooler halo strength is 0.10 (day/dawn remain 200/0.18).
Cloud visibility, global fog, underwater depth and the shared **Sun / moon
disc** F10 tuning attenuate disc alpha. The workbench saves that multiplier
as `sun_disc_opacity`. The desired RGB gain is 1 for all other draws sharing the model
shader, including world objects, held models, HUD and the daytime sun.
A per-program value cache uploads only on first use or a gain transition:
the first non-moon draw resets a moon gain, and subsequent neutral draws skip
the redundant driver call. Renderer initialization clears the cache. The shader
multiplication is unchanged. The disc control does not change halo brightness.

The same per-program first-use/change-only policy now covers night strength,
night settings, HUD/viewmodel presentation, flashlight beam parameters and
flashlight tint. `UniformValueCache` compares exact float bytes without an
approximation or epsilon. Desired values are still computed on every draw,
including NV/daytime/off/death and non-world transitions; camera UBO inputs
are still rebuilt every call. A separate full-packet cache now skips only
identical 240-byte UBO uploads, with invalidation for partial water writes. Both program maps clear on renderer initialization.
The redundant direct sun/moon `uNightStrength` write was removed so the shared
helper owns it. All three builds pass 11/11 CTest and 58 focused renderer-policy cases pass.
An isolated actual-model-shader test matches 640 cached/uncached RGBA pixel
comparisons (1e-7 tolerance); synthetic repeated requests require 323 rather
than 323200 uploads. Controls that always upload or never upload are rejected.
These counts are not a whole-frame benchmark or visual gameplay acceptance.

`night_moon_glow_strength` independently scales the cooler sky halo: 100 retains
its existing 0.10 base strength, 200 doubles it, and 0 disables only the halo.
The accepted range is 0..1000 percent. Cloud/fog fading and halo radius/colour
remain unchanged; the daytime sun still uses 0.18 regardless of this setting.
The control and default config entry are tested and Shipping-deployed for
owner testing. Restart the hunt to apply a config change.

An isolated hidden GPU probe compiled the actual `model.frag` and verified
100/128/200/1000-percent gains with both full and quarter visibility, additive
blending, RGBA32F and RGBA8 targets. Above-100-percent gain brightens the
synthetic moon texel; float output tracks the expected contribution, while
normalized output eventually saturates. Reset-to-1 non-moon draws pass.
A subsequent cached-versus-unconditional GPU probe matched the same synthetic
pixel outputs (tolerance 1e-7), including the non-moon reset, while reducing
uniform uploads from 2020 to 17 across repeated requests. A native 120-frame
sequence with 1000 ordinary draws per frame requires 240 rather than 120120
uploads at non-neutral moon gain; at gain 1, repeated requests need no uploads
after first use. These are call-count checks, not measured frame-time gains.
This is not visual gameplay acceptance or an exact real-moon texture comparison.
Local evidence: C2 `build/moon-rgb-gpu-probe.cpp`,
`build/moon-rgb-gpu-probe-results.log` and `build/moon-rgb-focused.log`.
The earlier native alpha-cap probe established why opacity was not a useful
unbounded brightness control. The RGB implementation is built/tested and
Shipping-deployed for owner testing; visual acceptance remains pending.

The cloud-visibility heuristic still samples the rendered sky; its response to
the new palette needs in-game checking, especially around cloud edges and NV
toggles. Do not interpret unit tests as proof of identical cloud/moon dynamics.

## Testing and deployment

Tests cover settings/ranges, obsolete-selector handling, dawn/day/NV bypass, full/partial
beam restoration, cone/range endpoints, sky/fog grading, shader-copy parity and
draw-path uniform contracts, equipment-state priority, readability bounds,
night-vision gain/lift/shoulder/tint ranges and UI transparency. A hidden-GPU
probe compiles the shipped `night_vision.vert`/`.frag` pair and matches rendered
pixels against the reference maths across gain, lift and grey levels, including
black-at-maximum-gain. None of it establishes a good-looking final image.

Deploy the matching OpenGL executable and all shaders together. Shader defaults
now match Moonlit; mixing them with older executables is not supported.

Manual acceptance should check the single Moonlit look at repeatable locations:
- Clear ground, dense vegetation, animal silhouettes and water.
- Flashlight off/on; center, edge and range falloff; zero intensity.
- NV off/on, including NV plus flashlight.
- NV gain/lift at their limits: dark ground must not lift to a flat green, and
  bright sky, moon and muzzle flash must roll off rather than clip. Bloom at 0
  and 100; grain and scanlines visible but not distracting; vignette corners.
  Check the workbench overlay stays ungraded and the HUD remains readable.
- Die with the flashlight on: the beam and flashlight-driven UI restoration
  stop at death; pressing the flashlight key during the kill animation does
  not relight it. Check a new hunt still starts with the flashlight off.
- Fog entry/exit, cloud edges, moon visibility and underwater views.
- Moon glow at 0/100/200: compare the halo and confirm disc brightness is
  unchanged. Check clouds/fog still fade it and daytime sun glow is unchanged.
- Moon brightness at 100/128/200 and a high value; compare disc detail and
  clipping. Check switching to day does not retain the moon gain.
- Map/exit/pause, compass/wind, weapon body/highlights and aiming-mark visibility.
- Toggle equipment with an overlay open; dismiss it and check for stale patches.
- Dawn/day appearance, HUD readability and zero-intensity behavior.

Use a disposable installation unless the owner separately authorizes live
deployment/testing. See [building/deployment](BUILDING.md).
