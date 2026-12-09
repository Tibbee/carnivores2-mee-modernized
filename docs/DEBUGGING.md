# Debugging, logging and data validation

Written for the two kinds of person who end up here: someone whose hunt crashed
or behaved strangely, and someone who just changed a map or `_RES.TXT` and wants
to know whether the problem is their data or the engine.

## Keys

| Key | |
|---|---|
| `F10` | Tuning menu. OpenGL builds open the native workbench (Fog, Waves, Water, Sun, Night/Night Vision, Beam, Audio, Collision, and Gameplay tabs; sliders or exact entry, `D` dumps to the log, and Fog/Waves/Water/Sun/Night/Beam/Audio changes can save to `config.cfg`). Software builds keep the legacy 3-tab text panel (`+`/`-` adjusts, `PgUp`/`PgDn` switches tab, `D` prints, `F10` closes). |
| `F11` | Capture one second of per-frame CPU/GPU counters to a CSV. OpenGL builds compiled with `GL_PERF_HOOKS` only. |
| `F12` | Screenshot. |
| `F9` | Quit the hunt cleanly. |
| `Enter` | Toggle fullscreen. Disabled in survival mode. |

The `F10` menu is live: changes take effect on the next frame, so you can stand
in the water and lower fog density until you can see. Software builds keep the
legacy text panel described below and do not save to disk (`D` prints values to
the log so you can copy them manually). OpenGL builds open the native workbench
(see [LIVE-WORKBENCH.md](LIVE-WORKBENCH.md)) for those controls plus Water,
Night/Night Vision, Beam, Audio, Collision, and Gameplay tabs, and let you save
Fog, Waves, Water, Sun, Night, Beam, and Audio settings directly to `config.cfg`
through the review panel. `D` prints the current values and `playertable` lines
to the log.

The legacy panel's three tabs:

| Tab | Values |
|---|---|
| **FOG** | vertical range, vertical strength, curve exponent, soft cap base, cap camera boost, base density multiplier, camera depth multiplier |
| **WAVES** | primary swell, secondary cross-wave, fine detail amplitudes, speed |
| **SUN** | master glare strength, sun/moon disc alpha (multipliers on the computed values; `0` disables the layer) |

## Log files

All written next to the executable, which is also why the deployed directory is
the working directory when you test.

| File | |
|---|---|
| `carnivor.log` | Structured runtime log. Session start and clean exits are recorded here. |
| `render.log` | The older `PrintLog` channel, plus the AI trace when that's enabled. |
| `menu.log` | The standalone menu. |
| `glperf-*.log` | Rolling one-second averages, only with `GL_PERF_HOOKS` and `glperf_logging 1`. |
| `glperf-capture-*.csv` | The `F11` capture. On GPU terrain, `terrain_tile_candidates` counts submitted tiles; `terrain_emitted_tiles` and `terrain_vertices` are `-1` (unmeasured). CPU precache counters are zero. |

Enable the verbose channel with `verbose_logging 1` in `config.cfg`.

## Tracing creature behaviour

If a dinosaur does something you didn't ask for, this is the first thing to
turn on:

```
ai_logging 1
```

It writes to `render.log` and costs nothing when idle. Two kinds of line:

- **One per hunter event**: sight, scent, a heard shot, a hit, a call,
  contact-range promotion, aquatic proximity, startle scatters. Every awareness
  acquisition is logged, so the trigger for any reaction is always visible.
  Perception refreshes stay silent, otherwise the file drowns.
- **One per second per reacting creature**: species name and id, state,
  position, the destination it has actually stored, the live distance to the
  hunter, and how much reaction time is left.

The second kind is the one that answers questions. When an animal walks away
from you instead of toward you, the line tells you whether it thinks you're
somewhere else, whether its timer already expired, or whether it never
registered you at all. You do not need a debugger for any of that.

`verbose_logging 1` also turns this on, but the separate switch is clearer about
what you did.

## Validating mod data

The engine opens data by paths recorded in its own scripts, and a missing file
is a fatal halt rather than something it skips past. So before you file a bug
about a map that won't load, check the data.

```
pwsh tools/check_huntdat.ps1 -GameDir E:/Games/CarnivoresLegacy
```

It walks the same paths the engine does and reports:

- every model path in `HUNTDAT/_RES.TXT` that doesn't exist, with the entry that
  names it
- every area slot in `_MENU.TXT` (or its `_RES.TXT` fallback) whose `.map`/`.rsc`
  pair is incomplete, and that combination halts the game at map load
- `.c2map` descriptors whose launch path has no complete pair
- the trophy room pair the menu opens
- missing description and thumbnail files

It changes nothing, the output is meant to be pasted into a bug report, and it
exits `1` on errors. `-Strict` also fails on warnings. Textures and sounds are
deliberately not checked, because the engine reports those differently and
listing them would be noise.

For equipment prices, icons and descriptions, also run:

```powershell
pwsh tools/check_mod_assets.ps1 -GameDir E:/Games/CarnivoresLegacy
```

It checks shop keys, effective overrides, image formats, text and block
placement without changing the installation. `-Strict` also fails on warnings.
[MODDING-SHOP.md](MODDING-SHOP.md) explains the supported authoring syntax.

### Strict load mode

By default the engine is forgiving on purpose. Malformed scalars keep a
fallback, out-of-range indices clamp, overlong text truncates, and each recovery
writes a diagnostic naming the line it came from. Old mods and 25-year-old
scripts keep working.

When you're validating a mod and want the first problem to stop everything:

```
load_mode strict
```

Or set `C2_STRICT_DATA=1` in the environment, which is easier for CI. Strict
mode halts on recoverable scalar/index problems. Structurally malformed files
and values that can't be made safe at all stay fatal in both modes. Menu art
and description diagnostics remain nonfatal; use the shop checker's `-Strict`
option when validating those assets.

`tests/test_legacy_scalar_differential.cpp` pins every recovered value to what
the original `atoi`/`atof` would have returned, so if someone ever tightens a
rule enough to break an old mod, it fails in CI before it reaches your hunt.

## `config.cfg`

`movement_mode modern` is the default. In a standard hunt the player
starts at a run, **Q** toggles walking, **Left Shift** holds sprint, and
**Z** toggles prone. Set `movement_mode classic` and restart the menu and
game for the original walk/run toggle. Classic starts at a walk and uses
the profile's Run/Sprint binding (**Left Shift** by default) to toggle
running. Sprint, stamina, and prone are disabled in Classic. The Controls
menu shows the bindings used by the selected mode.

Both modes use the mod's basic movement tuning from `HUNTDAT/_RES.TXT`
and the eased camera bob. Modern-only Walk and Prone bindings stay in
`config.cfg` so they are available when switching back.

Set `sight_overhaul 1` and restart the game to try experimental sight in
standard single-player hunts. Use `sight_overhaul 0` for the legacy comparison.
Predators use a 210-degree vision cone with a 150-degree rear blind spot, while
herbivores and defensive animals use a 270-degree cone. With `ai_logging 1`,
`render.log` records `sight_glance` when an idle creature turns toward a partial
sighting, and `sight` or `scent` when it acquires you. Compare a walk, run and
sprint past the same dinosaur at the same distance. Approach from downwind so
scent is less likely to decide the encounter first.

Set `hearing_overhaul 1` to enable experimental movement and action hearing in
standard single-player hunts (`hearing_overhaul 0` disables it). Prone crawling
is silent, crouching is quiet, running and sprinting carry farther, shallow water
splashes and hard landings are louder, and reloads/pumps/dry-fire clicks carry a
short distance. Faint sounds make idle creatures glance toward the noise
(`hear_glance`), while repeated or close loud sounds trigger a fixed-position
investigation or flee reaction (`hear_step`, `hear_splash`, `hear_land`,
`hear_weapon`) without revealing your live position. Test by sneaking downwind
behind a dinosaur while prone vs. sprinting or splashing behind its blind spot.

Generated with inline documentation on first launch if it doesn't exist. The
menu rewrites only the keys it owns; your comments and any keys it doesn't know
about survive. Values are validated on load.

| Key | Default | |
|---|---|---|
| `renderer` | `1` | Selects the binary launched by the menu: 0 Software, 1 OpenGL. Each engine binary's backend is fixed at compile time. |
| `fov` | `62` | Degrees, 35-90. |
| `object_detail` | `48` | View distance / object detail, 24-96. |
| `fps_limit` | `1` | 0 unlimited, 1 = 60, 2 = 120, 3 = 240. |
| `display_mode` | `2` | 0 windowed, 1 exclusive fullscreen, 2 borderless. |
| `resolution` | unset | e.g. `1920x1080`. Omit to use the profile's own resolution. |
| `verbose_logging` | `0` | Verbose runtime logging. |
| `ai_logging` | `0` | AI awareness trace. See above. |
| `sight_overhaul` | `0` | Experimental movement-based dinosaur sight and rear blind spots (`1` enables in standard hunts). |
| `hearing_overhaul` | `0` | Experimental movement and action dinosaur hearing (`1` enables in standard hunts). |
| `load_mode` | `lenient` | `strict` halts on the first recoverable data error. |
| `movement_mode` | `modern` | `modern` (hold sprint, walk toggle, prone) or `classic` (run toggle, no stamina/prone). |
| `walk_key` | `81` | VK code for Modern walk toggle; `81` is `Q`, `0` = unbound. |
| `prone_key` | `90` | VK code for Modern prone toggle; `90` is `Z`, `0` = unbound. |
| `nightvision_key` | `78` | VK code; `78` is `N`. |
| `night_moon_brightness` | `128` | OpenGL moon-disc RGB brightness, `0..1000` percent; `100` = original. Independent of world/sky and halo. |
| `night_moon_glow_strength` | `100` | OpenGL moon-halo strength, `0..1000` percent; `0` off, `100` existing, `200` double. Independent of disc and daytime sun. |
| `night_lighting` | obsolete | Ignored compatibility key; OpenGL uses one tunable Moonlit look (see [night lighting](NIGHT-LIGHTING.md)). |
| `night_world_brightness` | `22` | Moonlit world gain, `5..100` percent. |
| `night_desaturation` | `85` | Moonlit desaturation, `0..100` percent. |
| `night_sky_brightness` | `60` | Moonlit authored sky texture gain, `5..100` percent. |
| `night_vision_gain` | `100` | OpenGL night-vision luminance gain, `100..800` percent; `100` leaves the scene unchanged. |
| `night_vision_lift` | `60` | Night-vision shadow lift, `0..100`; the gamma exponent is `1 - lift/200`. |
| `night_vision_bloom` | `30` | Night-vision halation around above-shoulder pixels, `0..100`. |
| `night_vision_grain` | `10` | Night-vision sensor noise, `0..100`; multiplicative so black stays black. |
| `night_vision_vignette` | `45` | Night-vision edge darkening, `0..100`. |
| `night_vision_scanlines` | `0` | Night-vision raster-row darkening, `0..100`. |
| `night_vision_red` | `0.20` | Night-vision phosphor red channel, linear `0..1`. Tube floor follows at 9 percent. |
| `night_vision_green` | `1.00` | Night-vision phosphor green channel, linear `0..1`. |
| `night_vision_blue` | `0.36` | Night-vision phosphor blue channel, linear `0..1`. |
| `flashlight_key` | `70` | VK code; `70` is `F`. Works only on hunts started with the flashlight accessory. |
| `flashlight_inner_angle` | `14` | Half-angle in degrees, full strength inside it. |
| `flashlight_outer_angle` | `26` | Half-angle where the beam fades out completely. |
| `flashlight_range` | `6000` | World units; `256` is one terrain cell. |
| `flashlight_intensity` | `500` | Percent. `500` multiplies lit surfaces by up to `6.0` before roll-off. |
| `sky_mode` | `1` | `0` legacy camera-coupled, `1` world-level plane, `2` direction-based dome. |
| `sky_mode_soft` | `0` | Same values for the software renderer, separate key because mode `1` bands in software. |
| `sky_horizon_drop` | `12` | Degrees. Lowers mode `1`'s compression singularity below the horizon. `0` is a plain level plane. |
| `sky_dome_scale` | `384` | Texels per radian for the dome. Larger = smaller clouds. |
| `terrain_mip_level` | `3` | `0..3` over the 128/64/32/16 chain. `3` uses the whole chain; `1` matches old D3D/3DFX; `0` disables filtering. |
| `water_mipmap` | `1` | Software renderer only. Distanced water vs. legacy full resolution. |
| `water_wave_fade_rings` | `8` | Rings over which wave displacement fades to zero before the legacy cutoff. `0` is the hard cutoff. |
| `boundbox_fit` | `0` | Experimental `ofBOUND` oriented footprint fit (`0` stock axis-aligned boxes, `1` fit oriented rectangles). |
| `boundbox_fit_win` | `20` | Minimum padded-area win percentage (`0..100`) before a fitted collision box replaces the axis-aligned one. |
| `boundbox_slope` | `0` | Experimental `ofBOUND` sloped surfaces (`0` flat tops/bottoms, `1` walkable ramps and tilted underside slabs). |
| `gpufeatures` | `255` (all on) | Bitmask. `0` disables every GPU optimisation. Bit 7 (`128`) selects GPU terrain and water; `127` keeps them on the CPU. |
| `glperf_logging` | `0` | Requires a `GL_PERF_HOOKS` build. Writes `glperf-*.log`. |

Shader-tuning defaults (also saved by the F10 workbench): `uw_fog_base_density` (`0.23`),
`uw_fog_camera_depth` (`0.10`), `uw_fog_vertical_range` (`1488.6`),
`uw_fog_vertical_strength` (`85`), `uw_fog_curve` (`1.94`), `uw_fog_cap` (`85`),
`uw_fog_camera_cap` (`100`), `water_wave_primary` (`14.58`), `water_wave_cross`
(`8.10`), `water_wave_detail` (`5`), `water_wave_speed` (`0.50`), `sun_glare`
(`1`, `0` disables fullscreen daytime wash), `sun_disc_opacity` (`1`), and
`flashlight_tint_r`/`g`/`b` (`1`, `0.902`, `0.784`).

The menu also writes the last launched hunt setup (`hunt_area`, `hunt_dinos`,
`hunt_weapons`, `hunt_utils`, `hunt_time`) to `config.cfg`; delete those lines
if you want the menu to return to entry defaults.

The config completion helper appends missing supported defaults without
replacing existing values, comments, or unknown keys, and writes a backup first.
See [config completion](../tools/c2_config_defaults_README.md) for the rules.

Audio reverb uses `envN_decay`, `envN_decayhf`, `envN_diffusion`, and
`envN_reverb` (`N` selects the environment: `0` Generic, `1` Plate, `2` Forest,
`3` Mountain, `4` Canyon, `5` Cave, `6` Special-1, `7` intentional no-op,
`8` Underwater). Generated `config.cfg` files list all 32 keys for the eight
active environments with their compiled defaults; edit any value and restart (or
tune and save from the OpenGL F10 Audio tab, OpenAL EFX required).

`config.cfg` is generated only when missing, so older configs keep using
compiled defaults for newer keys until added. To inspect effective settings,
check the startup `Config effective:` lines in `render.log` against the defaults
here and `CreateDefaultConfig()` in `Hunt/Game/ConfigFile.cpp`.

## Performance

`GL_PERF_HOOKS` is on in `ogl-release` and `ogl-debug`, off in
`ogl-release-shipping`. With it compiled in, `glperf_logging 1` writes rolling
one-second averages and `F11` captures 120 frames of per-frame counters to CSV.

For anything you intend to keep, use the capture harness rather than a manual
run. `tools/c2_capture_matrix.ps1` plays fixed scenarios at fixed coordinates and
resolutions and preserves a self-contained evidence set per run: `frame.png`,
the runtime logs, and a `summary.json`:

```powershell
pwsh tools/c2_capture_matrix.ps1 -Renderer gl
pwsh tools/c2_capture_matrix.ps1 -Renderer soft
```

Sessions are suffixed `-gl-` and `-soft-` so they never mix. A `soft` run omits
the GL-only machinery instead of emitting zeros for it, and a stray GLPerf file
in a software run is treated as a failure. `tools/c2_capture_README.md` has the
full comparison. There are dedicated capture scripts for the flashlight and for
the sky modes.

## Spot-checking OpenGL pocket fog and scenery culling

To inspect OpenGL water pocket fog, sky horizon fade, and instanced scenery
face culling in stock Fern Basin (`AREA1`), look north from Survey Ravine at
`(492.5, 661.5)` and Glassfern Sink at `(783.5, 770.5)` (tile coordinates), and
walk across the wisp boundary near `(182, 760.5)` and the `Fog[11]`/`Fog[10]`
boundary near `(196, 721.5)`. Clear bit 7 of `gpufeatures` (for example `127`)
if you want to compare the CPU terrain path against GPU terrain.

## Tests

With `C2_BUILD_TESTS=ON`, the current x86 MSVC configuration registers 16 CTest
entries for menu-only or Software builds and 17 for OpenGL (which adds the
hidden-GPU probe). The Release presets, including `menu-release`, default tests
off; see [BUILDING.md](BUILDING.md) to enable them. The default entries use
synthetic or source-tree fixtures and do not require an MEE data set.

| Test | Covers |
|---|---|
| `Carnivores2Tests` | Core math, parsing and validation, AI, game/trophy state, config, memory, rendering policy and other unit contracts |
| `Carnivores2Tests.FogSampling` | Production fog sampling |
| `Carnivores2Tests.UIText` | Production HUD text layout |
| `Carnivores2Tests.LoaderContracts` | Real `SoundLoader.cpp` entry point |
| `Carnivores2Tests.PictureLoaderContracts` | Real `PictureLoader.cpp` dimension and truncation checks |
| `Carnivores2Tests.CommandLineContracts` | `ProcessCommandLine()` with real global state, including `prj=` / `server=` bounds |
| `Carnivores2Tests.MenuResourceContracts` | Menu `_MENU.TXT` reader and `_RES.TXT` fallback through real `ReadCharacters()` / `ReadWeapons()` |
| `Carnivores2Tests.WorkbenchRuntime` | Workbench runtime, session, collision and config behavior |
| `Carnivores2Tests.WorkbenchGPU` | Hidden-context workbench and shader probes (OpenGL only) |
| `Carnivores2Tests.AudioBackend` | Production game audio backend contracts |
| `Carnivores2Tests.MenuAudioBackend` | Production menu audio backend contracts |
| `Carnivores2Tests.ScriptParserContracts` | Real `_RES.TXT` readers, including text-field and block-dispatch boundaries |
| `Carnivores2Tests.HunterHearing` | Hunter hearing behavior |
| `Carnivores2Tests.ConfigDefaults` | Config-default source/template and preservation checks |
| `Carnivores2Tests.PerfTools` | Offline performance-tool validation |
| `Carnivores2Tests.HuntdatValidator` | `tools/check_huntdat.ps1` against fixtures |
| `Carnivores2Tests.ShopAssetValidator` | Shop checker against placement, alias, price, comment and asset fixtures |

The `*Contracts` tests deliberately link the production source file rather than
reimplementing it. If one of those breaks, it's because the real entry point
changed behaviour.

Two more, `SmokeTest` and `TrophySmokeTest`, run the deployed game and need
`-DENABLE_DEPLOYED_SMOKE_TEST=ON` plus `CARNIVORES_LEGACY_DIR` set. See
[BUILDING.md](BUILDING.md).

## Before filing a bug

It saves a round trip if the report includes these:

1. `carnivor.log` from the session, including the clean exit line if you got one
2. Your `config.cfg`
3. Which renderer (`v_gl.ren` or `v_soft.ren`) and the resolution
4. The map or area name, and whether it loads at all or loads and then misbehaves
5. Output of `tools/check_huntdat.ps1` if a map is involved
6. For a creature that won't do what you expect: a slice of `render.log` with
   `ai_logging 1` on, covering the moment it went wrong

The first four cover most of it. The last one turns an AI argument into a
readable log.
