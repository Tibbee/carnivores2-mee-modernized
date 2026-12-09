# Changelog

Notable changes to Carnivores 2 - Modder's Engine v1.11 (Modernized)
are listed here.
Based on [Keep a Changelog](https://keepachangelog.com/).

Release summaries for copying into downloads live in `release-notes/`.

## [v1.1.9.3-modernized-beta] - 2026-12-09

This release brings a major OpenGL performance jump, moving terrain and water
rendering onto the GPU, removing synchronous sun occlusion stalls, and
opening up the OpenGL view radius from 230 to 384 cells. It also adds Modern
sprint and prone movement alongside Classic controls, tunable phosphor night
vision, terrain-projected character shadows, optional sight and hearing overhauls
for dinosaurs, direct `config.cfg` saving from the F10 workbench, and Large
Address Aware on-demand memory commits so heavy mods have twice the virtual
address headroom on 64-bit Windows.

Beta pre-release built on `v1.1.9.2-modernized-beta-hotfix`. Ships
the classic GDI `Carnivores2Menu.exe` from `main` (without the experimental
OpenGL menu shell or unreleased MEE 1.2 changes). See
[`release-notes/v1.1.9.3-modernized-beta.md`](release-notes/v1.1.9.3-modernized-beta.md).

### Renderer and shaders

- Terrain and water now render in GPU vertex and geometry passes,
  cutting per-frame CPU terrain preparation and raising the maximum OpenGL
  render radius from 230 to 384 cells (`gpufeatures` bit 128 lets you switch
  back to the 230-cell CPU path). Water-wave phase precision stays consistent
  under Release optimization.
- Sun occlusion queries run asynchronously instead of reading back
  depth mid-frame and stalling the pipeline.
- Creature and object silhouette shadows project onto terrain relief without overlapping double-darkening.
- Night vision now runs a tunable phosphor pass.
- Pocket fog applies to water surfaces and submerged terrain, sky/horizon fade
  is smoothed, and legacy instanced scenery face visibility is restored.
- Viewmodel camera fog stays bounded below nearby world geometry, and 2D/NDC
  overlays clear stale fog and tint uniforms.

### Memory and stability

- Memory arena pages commit on demand in 1 MiB chunks with a 16 MiB warm reset
  floor, lower 4 MiB initial heap commit, and Large Address Aware (LAA) enabled
  for double the x86 virtual address headroom on 64-bit Windows.
  Heavy mods that overflow the arena fall back cleanly to heap allocation
  instead of halting.
- Model RAII lifetimes and `MEM_DEBUG` diagnostics were hardened,
  and GPU, menu, and Win32 handle leaks across sessions were plugged.

### Movement, AI senses, and workbench

- Added Classic and Modern hunter movement modes and exposed optional hunter
  settings to mod scripts via `playertable` (idea inspired by LastFlareZ).
- The F10 workbench can tune movement parameters live and save shader values
  to `config.cfg`.
- Added optional experimental dinosaur sight, directional rear
  blind spots, and hunter-movement hearing.

### Gameplay and session fixes

- Cleaned up session classification and Survival detection.
- Retry statistics now persist across retries while excluding the trophy room,
  Survival spawn halts name the failing area, and observer sessions stay
  weapon-free.
- Saved weapon indices are validated on trophy load and ship
  spawn points stay inside map bounds.

### Licensing

- Modernization source code switched from MIT to **MPL-2.0**.
  Earlier releases through `v1.1.9.2-modernized-beta-hotfix` remain
  MIT; Action Forms and upstream MEE exclusions are unchanged.

## [v1.1.9.2-modernized-beta-hotfix] - 2026-11-14

This hotfix doubles the dynamic character roster metadata limit so large mods
can load up to 3,667 definitions on x86 Release, preserves legacy spawn math for
reversed region bounds like Area 7's Poacher Trap, stops stale ambient audio
from surviving level reloads, and fixes empty-weapon startup in the Trophy Room
and Observer mode.

**Beta hotfix** for `v1.1.9.2`. Update the menu and both renderer binaries,
including `v_soft.ren`. See
[`release-notes/v1.1.9.2-modernized-beta-hotfix.md`](release-notes/v1.1.9.2-modernized-beta-hotfix.md).

- Double the character-roster metadata budget from 64 to 128 MiB, allowing
  3,667 definitions in x86 Release/Shipping instead of 1,833. Storage still
  grows with the loaded data; the script, pack-type and live-population
  limits remain unchanged.
- Preserve the legacy spawn calculation and RNG sequence for working reversed
  region bounds, including the stock Area 7 Poacher Trap. Only undefined spans
  recover to zero; reversed bounds are no longer universally clamped to zero.
- Ambient and moving-ambient channels now include the resource generation when
  deciding whether to keep a sound. A reused sample address/length after a
  level-resource reload no longer bypasses the buffer-cache invalidation.
- Restore trophy-room entry with the menu's intentional `wep=0` loadout.
  Unarmed trophy-room and observer sessions keep their weapon hidden and use
  a safe metadata index; ordinary hunts still reject an empty weapon selection.

## [v1.1.9.2-modernized-beta] - 2026-11-09

This release introduces the native F10 modder workbench in OpenGL with safe
`config.cfg` saving, dynamic character rosters past the 128-entry limit, custom
shop prices/icons/descriptions in `_MENU.TXT`, Moonlit night lighting with a
working flashlight accessory, fixed water footsteps on bridges and after long
Windows uptimes, optional oriented/sloped object collision, and matching sky
and water fixes for the Software renderer.

**Beta pre-release** built on `v1.1.9.1-modernized`. See
[`release-notes/v1.1.9.2-modernized-beta.md`](release-notes/v1.1.9.2-modernized-beta.md)
for user notes and known beta limits. The v1.1.9.1 items at the end are kept for
context.

### Water sounds and footsteps

Dry decks and objects above water now use land footsteps. The old `ONWATER`
test only checked whether the tile was flooded, so walking on a bridge,
causeway or other object above a river played the water footstep set and
spawned ripple circles on the water surface below. The check now also requires
the player's feet to be at or below the water surface. Wading in
shallow water and surface swimming keep their water footsteps.

Dry-land footsteps no longer become water splashes after long uptime. After
roughly 24.9 days of Windows uptime, `timeGetTime()` becomes negative and
`RealTime % 3` indexed before the dry-step array, selecting loaded water impact
samples on dry terrain. Landing, dry and wet footsteps now use one unsigned,
bounded sample index.

Level reloads cannot return the previous level's cached sound. OpenAL buffers
are keyed by sample pointer, length and a resource generation, and retired
buffers are swept only after their voices and ambient sources release them. That removes another route to wrong water or ambient audio after
leaving and re-entering a level.

### Workbench

The OpenGL F10 panel is now a native Dear ImGui inspector. It replaces the old
GL panel and keeps the same thirteen Fog, Waves and Sun controls.

- Fog, Waves and Sun controls have sliders, validated exact entry, loaded
  resets and comparison, grouped undo/redo, help text and a change review.
- Night and Beam tabs expose the existing night grading, moon controls,
  flashlight intensity, reach and cone angles, plus a session-only RGB tint.
- The Water group exposes `water_mipmap` and `water_wave_fade_rings`.
- The Audio panel exposes 32 reverb fields across banks 0-6 and 8.
  Environment 7 stays dry and read-only.
- The collision inspector shows a bounded nearby-placement list, copied loaded
  `ofBOUND` slots, selected and resolved floor/ceiling contributions, and a
  default-off X-ray of the actual oriented geometry. A selection now lasts for
  the object's lifetime instead of four cells around the player.
- A review step can write changed, recognized keys to `config.cfg`. The merge
  preserves comments and line endings, updates only the value token, keeps a
  numbered `.before-workbench.bak` snapshot and replaces the file atomically.
  A refused save leaves the original file untouched.
- The panel labels each field's persistence and can emit a pasteable dump of
  the registry and recognized keys.
- F8 hands input to and from the hunt. Escape returns from Test to the UI.
  Opening the panel does not pause the simulation.
- The software renderer now draws its legacy F10 panel instead of accepting
  keys with nothing on screen. The native Dear ImGui workbench is
  still OpenGL-only.

The performance tooling moved into `tools/perf`. It covers isolated scripted
captures, strict bracketed reports and the CSV statistics helper. See
`tools/perf/README.md` and `docs/LIVE-WORKBENCH.md`.

### Dynamic character roster

Character definitions are no longer limited to a fixed 128-entry array.
Storage is sized from the `characters` entries in `_RES.TXT`; model records are
frozen before placement so live character pointers stay valid.

Spawn links and trophy-group membership grow as needed. Live-character,
AI-family, trophy-display, pack-member and per-definition spawn-info limits
remain separate and enforced.

Saved trophy `.sav`/`.sab` layouts are unchanged. Definition IDs remain
script-order IDs, so append variants instead of inserting or reordering entries
if old saves must keep referring to the same animals.

On x86 the metadata budget allows up to 1,833 definitions, and 1,024 fits
inside it. This does not mean a 1,024+ roster can spawn every definition in one
hunt. The 1,024-entry pack-type table, the 16 MiB `_RES.TXT` input budget, 256
live-character slots, 128 AI families, 128 trophy display slots and the menu's
32-bit launch flags still apply. Automated roster tests currently reach 513
definitions.

See `docs/MODDING-ROSTER.md` for authoring and capacity details.

### Shop, night and flashlight

The shop supports named prices and icon/text redirects for existing equipment
rows, plus a read-only shop checker. Legacy positional prices still work.
Dynamic shop rows are not implemented.

Moonlit night lighting has coordinated sky and fog grading, a Classic fallback,
and independent moon-disc RGB and halo-strength controls. The flashlight restores brightness and color inside its
beam; night vision wins when both are active. The flashlight is a seventh
hunt-screen item with its own price fallback and configurable key, cone and
range.

### Software renderer

- Sky modes 0 and 1 are implemented in software. The renderers use
  separate keys, `sky_mode` for OpenGL and `sky_mode_soft` for software, so the
  shipped defaults no longer force one renderer onto the other's sky.
- The legacy software sky keeps its original time-scrolled texture phase and
  unwrapped scanline step. The mode refactor had dropped `SKYDTime` and applied
  the level-plane step clamp to legacy mode, which froze and darkened the
  canopy into hard horizontal bands. Legacy mode is the original 1998 path
  again; mode 1 still uses the bounded level-plane step.
- Water tiles no longer backface-reject one half of a non-planar wave quad,
  which showed terrain through a diagonal tear.
- A hardware reload now recreates the software renderer instead of leaving a
  black 3D scene.

### Collision and terrain

- `boundbox_fit 0` keeps legacy axis-aligned boxes and remains the default.
  `boundbox_fit 1` enables oriented fitting at any baked angle. The former
  value `2` is no longer accepted.
- `boundbox_slope 1` fits the underside independently from the top, so wall
  head-clearance and ceiling queries follow the accepted lower plane instead
  of filling the space beneath a slab down to its lowest vertex.
- `terrain_mip_level` controls the GL terrain mip cap. The default keeps the
  stock 128+64 behaviour; higher values expose the full chain.
- `water_wave_fade_rings` ramps wave amplitude to zero instead of using the
  legacy hard cutoff. `0` reproduces the old gate exactly.
- The software water path honours its mip level again, and the shared
  camera-distance divide is guarded against a zero-distance tile.
- Terrain precache read footprints and cached wave expressions are covered by
  tests.

### Audio

- Backward footsteps match forward loudness. Environment 7 stays dry. Ambient
  transitions keep their live loop positions and reach their exact gain
  endpoints. Moving-loop buffer replacement stops before binding.
- Failed OpenAL uploads and setup roll back instead of claiming success.
  Optional EFX uses the device-scoped capability and complete entry-point
  checks. Listener pitch follows aiming. Shutdown joins the worker before
  teardown, and OpenAL skips unused terrain geometry.
- The game and menu share bounded RIFF parsing. PCM8/16 mono/stereo is
  normalized to mono16/22050, and all 73 deployed WAVs remain bit-exact.
  Unsupported, compressed or malformed WAVs fail cleanly, and a failed
  replacement keeps the existing samples.
- Saved OpenAL driver values 4 and 5 keep their legacy mapping.

### Safety and correctness

- The hunter-death body append is guarded at live-character capacity. Callers
  receive the appended body, and a body-independent camera fallback prevents
  indexing past `Characters[]` or following a removed demo target.
- The trophy pickup queue is bounded at its real capacity. A full queue drops
  the extra pickup request and its acknowledgement sound while still recording
  the trophy.
- Pack, killer and demo pointers are rebuilt after a character is removed.
  Stale pickup entries are dropped, and leader follow uses a bounded accessor.
- Bullets, particles, blood trails and ambient sounds use `memmove` and active
  counts for compaction instead of overlapping `memcpy` and fixed over-copies.
- Empty or oversized spawn-region lists fall back to the default map region.
  Zero or over-capacity idle-group counts are rejected before indexing their
  animation arrays.
- The MSVC `/analyze` pass fixed the caps-lock HUD gate, weapon morph phase,
  fish range defaults, trophy-save reads, the empty weapon selection and
  remaining Win32 result checks.
- Trophy exhibits no longer take bullet damage, rewrite their exhibit state or
  award score. The trophy room follows the profile view-distance setting.
- Weapon viewmodel fog is applied once, which removes the pocket-fog specular
  seam.
- The exit countdown and survival note no longer draw on top of each other.
- Two-digit trophy names work at profile 10+. Engine TGA validation
  is strict about the 16-bit format. Menu config keys are
  case-insensitive. F10 PgDn steps backwards.

### Menu, loaders and data

- Missing model files name the referring `_RES.TXT` entry. The menu refuses an
  incomplete area or trophy-room pair instead of launching into a file-open
  halt.
- Normal exits log `SESSION_EXIT` instead of `ABNORMAL_HALT`.
- The model loader checks `ReadFile`. The picture loader closes its file on
  every halt path. The empty weapon selection halts instead of reading
  `WeapInfo[-1]`.
- `config.cfg` gains missing supported defaults without replacing existing
  bytes or values. The engine and package defaults share one owner.

### Build, tests and tooling

- `ScriptParser.cpp` split into a driver plus Common, Tables, Spawn and
  Character translation units. The parser contract suite grew from 20 to 34
  cases before the extraction.
- The menu was split into `MenuInput.cpp`, `MenuDraw.cpp`, `ConfigIO.cpp`,
  script parsing, asset loading and profile IO units.
- Dead functions, stale comments and unused globals were removed. The test
  suite was consolidated from 686 to 487 cases while keeping every contract
  assertion.
- Per-preset MSVC warning baselines, OpenCppCoverage reporting and scoped LTO
  are in the CI/build path.
- CMake exports `C2_BUILD_TESTS` so release legs can skip test targets.

### Performance

- Identical full UBO uploads are skipped, and unchanged draw uniforms are
  cached per GL program.
- Sun occlusion sampling moved to frame start, before the depth clear. The
  measured area4_spawn run dropped frame CPU from 20.27 ms to 18.61 ms.
- The terrain precache sweep is bounded to its read set.

### Retained from v1.1.9.1

The v1.1.9.1 line already covered the lenient and strict script load policy,
the awareness resolver and timer ownership, the main pack and flee fixes, the
fish wander radius, trophy-room view distance, bullet-inert trophy exhibits and
weapon fog. It also added per-species `agressMulti` and the optional
`ai_logging` trace. Those changes remain in this build.

## [v1.1.9-modernized] - 2026-09-20

This release fixes menu-launched hunts and expands mod `_RES.TXT` compatibility
(longer asset paths, strict scalar parsing, nested pack blocks, and Survival
defaults), replaces infinite live-coordinate creature tracking on distant shots
and calls with finite awareness states, adds world-level and dome sky modes,
fixes trophy-room map/plaque bugs and oversized creature culling, and rolls in
post-tag T-Rex pursuit and script-parser hotfixes.

ModDB label: V6. Changes since `v1.1.8-modernized`, including post-tag hotfixes.

### Hotfixed after release
- Scale heard-shot and direct-hit reactions by authored aggression, restore
  the recent-damage range bypass, and search near the remembered event rather
  than running past it.
- Accept legacy numeric prefixes, C-style suffixes, and trailing tokens in
  `_RES.TXT` without accepting non-numeric or unsafe values.
- Correct hunt-submenu dinosaur pictures and descriptions for list entries
  sharing an AI slot.
- Accept zero-weight pack leaders and disabled/empty spawn data used by mods
  without accepting negative or non-finite weights.
- Restore T-Rex shot/hit pursuit and sight/scent promotion, immediate charge
  on hit, and avoid repeated alert-animation resets.

### Fixed
- Disable the hunting map in the trophy room. Map availability now follows
  stable trophy-room session identity rather than the replaceable game-mode
  slot, and rendering also rejects a stale map mode defensively.
- Keep the first trophy-room plaque linked to body slot zero. Static mounts
  are now excluded from hunter-perception updates, which previously rewrote
  the first mount's slot-valued state from 0 to AI state 2 before plaque
  lookup and consequently prevented both its information panel and removal.
- Erase transient map-circle pixels reliably after closing the area map. HUD
  dirty regions are retained even when a full texture upload is pending, the
  midpoint circle's inclusive final row and column are tracked, and loading
  cleanup clears the full runtime height instead of only 768 rows.
- Keep large scenery and animated characters visible while their origins are
  outside the viewport. Oversized map placements now use a coarse per-level
  spatial index and extent-aware frustum checks instead of depending entirely
  on terrain-origin collection. Scenery extents include base geometry and all
  map-object animation frames rather than trusting understated RSC height
  metadata. Character files cache a conservative sphere across every animation
  frame; OpenGL culling uses that scaled model extent,
  the configured FOV, and the authored gameplay radius as a minimum. The
  original engine used only the authored radius (for example, stock
  Brontosaurus specifies 400 despite an approximately 1,414-unit animation
  extent), which made long animals disappear at screen edges.
- Keep terrain edge rows visible while strafing and crossing the renderer's
  snapped camera grid. The optimized OpenGL row sweep now uses the camera's
  exact residual position and expands its frustum half-planes before rejecting
  a row, while retaining the existing per-tile culls and distance fade.
- Decouple creature perception from graphical view distance. Ordinary hearing,
  sight, aggression, flying, aquatic, and hunting-dog sensing retain the
  legacy 72-cell gameplay ceiling while rendering can extend farther.
- Replace live-position knowledge from distant shots with finite awareness
  states. Creatures investigate or flee from the shot position, retaliate or
  flee from a direct hit for 60 seconds, and acquire the hunter's current
  position only through independent detection.
- Make species that fear hunter calls flee from the call-time position instead
  of continuously tracking the hunter. Call reactions now expire normally and
  cannot replace stronger awareness from sight, scent, or direct damage.
- Prevent pack alerts from granting every member the hunter's live position.
  Members that have not independently detected the hunter now follow or flee
  from their pack leader; only independent detection enables attacks and kills.
- Keep scrolled hunt lists aligned with mouse selection. Dinosaur rows were
  always drawn from the start of the list while clicks included the scroll
  offset, so selecting a visible late-roster creature could show or toggle a
  different creature. Mouse-wheel offsets now clamp without unsigned wrap.
- Accept modded `_RES.TXT` name/file lines that v1.1.8 rejected. The script
  parser matched keys by searching the whole line for "file" or "name" and
  stripped the quotes in place, so a path containing "name"
  (`models/modname/x.car`), a `filename =` key, or a name value like
  `'Profile'` was read as the model-file field and halted with "Characters
  file missing, too long, or malformed". Keys are now matched by assignment
  name, the value is read without editing the line, and spaces or `//`
  comments after the closing quote are ignored, matching
  `reference/res-txt-format.md`. The game and standalone menu now share these
  parsing rules, and the game halt message names the offending line.
- Raise `_RES.TXT` asset-path fields from 48 to 96 bytes (`SCRIPT_PATH_MAX` in
  `Hunt/Core/GameTypes.h`) while keeping display names at their legacy size.
  Mods ship model paths past the old field width
  (`models/maphuntables/mauvev/_ostafrikosaurusNIGHTM.car` is 53 characters);
  v1.1.7 overflowed into the next struct member and v1.1.8 halted on the
  line. The `TDinoInfo`/`TWeapInfo` layout assertions and the
  `dispSighting`/parser buffers that print those fields are updated.
- Keep modded `_RES.TXT` text values away from the numeric and block
  dispatch. The character and weapon line readers now recognize `name`,
  `file`, `gunshot`, `pic1`, `picc`, and `bModel` before the numeric/flag
  checks and before the spawn/trophy/kill/death/idle block openers, so a
  value containing a field key or block name as a substring
  (`models/massive/x.car`, `models/spawninfo/x.car`, `'crossbow'`) can no
  longer halt with a numeric-format error or consume the rest of the
  character section as a block body.
- Stop the projected sky's cloud pattern from aliasing into a woven band near
  the horizon. The sky texture now generates a mip chain when it is uploaded,
  so the extreme minification at low view elevation resolves to the texture's
  local average instead of sampling the base level.
- Stop the standalone menu from rejecting legacy `_RES.TXT` files it used to
  load. The menu's character reader matched field keys by substring, so stock
  values selected the wrong field: the `ai` check matched the
  `file = 'models/main_hunt/para.car'` line ("main" contains "ai") and the
  strict integer read rejected a decimal `health = 13.5`; both threw and
  aborted the menu whenever no `_MENU.TXT` was present. Numeric and flag keys
  are now matched by whole assignment key (letter case relaxed, with both the
  `smell` and `smellK` spellings accepted) and `health` keeps the legacy
  decimal truncation the engine already used.
- Reject `_MENU.TXT`/legacy price blocks with more dinosaur or weapon entries
  than the loaded roster. `ReadPrices` indexed `g_DinoInfo`/`g_WeapInfo` past
  the end of the vectors on a malformed script; it now throws a script error
  naming the line. Stock `_MENU.TXT` matches the roster exactly (10 dinos,
  7 weapons), so shipped data is unaffected.
- Stop the standalone menu from launching hunts and trophy rooms with a
  corrupted command line. The base `reg=/prj=/din=/wep=/dtm=` arguments were
  used to construct a `std::stringstream`, and the accessory, score-mod, and
  display-mode appends then overwrote that prefix from position 0 while
  `.str()` kept the old length; the surviving tail replaced the project
  argument, so every menu-launched hunt halted with "Error opening resource
  file.rsc" regardless of the mod. The base arguments are now written into
  an empty stream through `MakeLaunchParamStream()`, with a regression test
  for the append contract.
- Keep a mod character file's explicit `BLANK` animation placeholder from
  crashing the renderer. The loader accepts the zero-frame record so later
  animation indices keep their file-defined meaning, but the morph path
  dereferenced its empty frame buffer; a phase without payload now leaves the
  model's current vertices alone, including a partial morph from or into a
  blank phase.
- Reject malformed or oversized launch values before they reach fixed engine
  buffers: `prj=`/`server=` copies are bounded and logged, and `res=`,
  `x=`/`y=`, `din=`, `wep=` and `dtm=` are parsed as whole values instead of
  matching anywhere in the argument. Release builds enable `/GS` stack
  protection again (`/GS-` had disabled it).
- Parse `_RES.TXT` scalar values strictly. Indices, counts, weapon animation
  references and spawn/pack references are validated against their fixed
  arrays, an invalid value halts with the offending line instead of silently
  reading as zero, and the legacy decimal spellings for `health` and
  `killdist` are preserved. Weapon `recoil` is a float again, restoring the
  stock X-Bow's `0.35`.
- Preserve the configured night fog colours. Night mode no longer zeroes the
  red/blue fog and sky channels; the night-vision tint is the separate
  overlay.
- Harden the loaders and spawn setup: animation/resource counts, character
  morph bounds, and WAV/BMP/picture inputs are validated before use, and a
  failed survival or pack spawn no longer publishes a partially written
  character.
- Replace the fixed-depth `{}` skipper in the game's `_RES.TXT` parser with a
  nested-block parser that ignores braces inside quoted values and `//`
  comments, so pack overrides containing a directly nested `region` block no
  longer desynchronise the rest of the file.

### Added
- Configure the sky cloud mapping from `config.cfg`. `sky_mode` selects the
  legacy camera-coupled pitch offset (`0`), a world-level projected plane
  (`1`, default), or a direction-based stereographic dome (`2`);
  `sky_horizon_drop` (degrees, default 12) lowers the plane's compression
  singularity below the true horizon the way the C1 offset did, and
  `sky_dome_scale` (texels per radian at the horizon, default 384) sizes the
  dome canopy. Values are parsed strictly (whole token, inclusive range); an
  invalid entry keeps the default instead of silently selecting a valid mode.
- Apply `_RES.TXT` `common {}` survival defaults for `-survival` launches:
  `survivalArea` (1-10) selects the area, `survivalWeapon` (1-10, one-based)
  selects the weapon, and `survivalDTM` (0-2) selects day/night. Explicit
  command-line `prj=`, `wep=` and `dtm=` take precedence, and an out-of-range
  value halts with a clear message instead of silently selecting a default.

### Changed
- The sky cloud plane is now level with the world instead of following camera
  pitch, so cloud rows no longer lean while turning. Fog, pocket fog, and sun
  glow are identical in every mode; `sky_mode 0` restores the previous
  altitude-derived offset.
- Survival spawns use the shared 40-cell safety radius instead of
  `ctViewR + 1`. A large view-distance setting made the old radius exceed the
  authored region, so every survival placement failed; ambients can now
  appear closer to the hunter at the default view distance.
- The standalone menu passes `din=0 wep=0` when launching the trophy room,
  matching the creature/weapon selection it actually resolved. Previously the
  engine kept its startup defaults for that launch.

## [v1.1.8-modernized]

This release fixes cross-pocket fog saturation, restores weapon specular and
env-map reflections, scales HUD text cleanly at high resolutions, stops cave
roofs from being culled away, fixes slot-six `external`/`area6` launches, adds
hunt-menu accessory prices, moves animated map scenery onto GPU instancing,
and adds double-click profile selection in the launcher.

ModDB label: V5. Changes since `v1.1.7-modernized`.

### Fixed
- Keep camera pocket-fog depth restricted to the camera's own pocket. A
  foreign pocket fog volume previously inherited the camera's in-fog
  depth, saturating distant objects into flat, fully fogged silhouettes
  the moment the player stepped into any pocket. Cross-pocket objects
  now keep their authored density and distance term.
- Restore weapon specular and env-map overlays. The viewmodel depth
  range introduced in v1.1.7 left the weapon body in a near slice but
  drew the specular and env-map passes at full range, so their window
  depth was ~20× the stored value and `GL_LEQUAL` discarded every
  fragment, so the reflections disappeared silently.
- Scale HUD box text with resolution and unmirror the radar question
  mark. Box artwork scaled with the resolution but the text inside it
  did not, jamming into the panel corner at 1440p; the GL radar
  question-mark was also mirrored.
- Stop culling map objects with buried origin cells. The origin-cell
  burial test removed whole roof sections in Manya's Paradise cave,
  exposing the sky from inside; the original D3D/3DFX renderers
  deliberately left this test disabled.
- Hide the ammo counter for the whole weapon put-away animation (state 3).
  The counter gate (`Weapon.state`) kept the bullet icons up until the
  holster animation finished and the state reached 0, after the gun had
  already left the screen and, on scoped weapons, after the FOV had already
  snapped back. Stock holster animations run 323-700 ms, so the leftover
  window was clearly visible on every weapon; the counter now hides as
  soon as the put-away begins and reappears when the next weapon starts
  raising.
- Launch slot six with the assets it validates: the menu now records which
  slot-six basename resolved (`external` on vanilla, `area6` on mods) and
  launches that name, and the engine's script parser aliases `external`→`area6`
  for `_RES.TXT` area filtering. Previously the menu launched `area6` even when
  it had validated `external.map` (clean abnormal resource halt on stock data),
  and a direct `external` launch applied every area's overwrite/addition blocks
  and crashed with an access violation after entering the game. File-open paths
  keep loading `external.map/.rsc`; menu log reports the resolved launch name.
- Release every persistent model/character owner and raw model buffer on
  shutdown; repeated in-process restarts keep level-arena use flat and clean
  shutdown reports no tracked leaks.
- Preserve heap-backed Level allocations in MEM_DEBUG reports instead of
  erasing them during an arena reset; allocation reports now include source,
  backend, generation, current-level peak, and session peak.
- Reject truncated or out-of-range model, character, resource, map, picture,
  sound, and `_RES.TXT` data before it can overflow fixed arrays or allocation
  arithmetic. Zero-byte arena allocations retain distinct ownership. Animated
  resource vertex counts and durations are validated,
  one-frame character animation interpolation is kept in bounds, and morph
  frame math no longer overflows 32-bit intermediates.
- Validate map texture/object/water references and the 64-entry landing list;
  fix the Software renderer's far-edge diagonal height-map read.
- Release all 256 model/sound slots, including valid zero-length sound entries.
- Make `-DMEM_DEBUG=ON` effective for non-Debug CMake configurations.

### Added
- Accessory prices in the hunt selection menu: the equipment list now
  shows each item's credit cost right-aligned next to its name (same
  style as the area/dinosaur/weapon lists), and accessories the account
  cannot cover are greyed out. The displayed value is the same price the
  selection click charges (`UtilInfo::m_Price` from `_RES.TXT` acces
  lines or the built-in defaults), so the list, the click gate, and the
  debit all stay consistent.
- Deterministic OpenGL performance-capture tooling with manifest-driven C2
  scenarios, repeated 120-frame samples, exact configuration/save/ReShade
  restoration, screenshots, hashes, machine provenance, and fail-closed
  CSV/GPU/runtime-log validation. Generated evidence remains ignored.
- Unit coverage for arena alignment, reset/restart lifecycle, loader arithmetic,
  animation timing, map references, exact reads, and script helper boundaries.
- Allocator-matched `make_heap_object<T>()` and `make_heap_array<T>()` helpers.

### Changed
- Instance synchronized animated map objects on the GPU. Shared-pose
  VBO refresh plus ordinary instancing replaces the per-placement CPU
  geometry build for animated scenery, keeping legacy lighting and
  asset formats. Transparent, water-intersecting, and oversized
  ground-lit cases stay on the legacy path.
- Restore the original double-click-a-name shortcut on the player registration
  screen: double-clicking a profile in the name list enters the menu directly
  (the same commit path as the GO button and the Enter key), so loading an
  existing player no longer requires a separate OK click. Single clicks still
  just select a profile.
- Precompute frame-invariant terrain-grid axis coordinates and yaw products in
  `PreCashGroundModel`; matched five-run captures reduce that CPU scope by
  5.4% without changing terrain or animated-water calculations.
- Profile terrain and water GPU draws directly around `glDrawArrays`, after
  stream synchronization and upload, so pass timings no longer attribute
  command-submission gaps to draw execution.

## [v1.1.7-modernized]

This release keeps Trophy Room kills mounted cleanly as static exhibits with
working plaques and exit banners, fixes side-aware `Left Shift` sprint and
NUL-padded `config.cfg` reads, draws held weapons in a near depth slice without
breaking red-dot sights, and keeps menu ambient music playing across submenus.

ModDB label: V4. Changes since `v1.1.6-modernized`.

### Fixed
- Mount trophy-room kills as static exhibits instead of live animals; the
  room no longer bounces back to the menu, and invalid saved species are
  skipped with a log line instead of crashing the load.
- Restore trophy-room collisions, hunt-info plaques, removal, the exit
  banner, and Escape save-and-quit so they survive game-mode slot changes
  (swimming, binoculars, map, pause).
- Match modifier-key bindings side-aware (default Left Shift sprint works
  on fresh saves) and fire toggles once per press instead of retriggering
  on Windows key auto-repeat.
- Read config.cfg past NUL padding: the engine no longer silently keeps
  its 60 FPS default when the file starts with NUL bytes; effective
  fps_limit/fov/object_detail are logged at startup.
- Keep world depth under viewmodels by drawing weapons in a near depth
  slice (depth-based post-processing and sun occlusion see the world
  again) while the gun stays always-on-top.
- Unity-magnification optics (red-dot sights) no longer take the
  scope-mask path: no viewmodel pop and no vanishing wind/compass
  overlays at 16:9.
- Menu: the sixth hunt slot falls back to area6.map for mods; ambient
  music continues across submenus and is silenced only around external
  processes (hunts and the trophy room).

### Notes
- Windows executable resources now report 1.1.7.0.
- config.cfg files padded with NUL bytes are recovered automatically on
  load (logged); resaving from the menu writes a clean file.

## [v1.1.6-modernized]

This release remembers your last hunt setup between sessions, adds configurable
OpenAL EFX reverb presets (`envN_*`) and the F10 Sun tab, fixes camera-pocket
fog blowout and scope/map transitions, and preserves comments and custom keys
when the menu saves `config.cfg`.

ModDB label: V3. Changes since `v1.1.5-modernized`.

### Fixed
- Retain camera-pocket fog on clear-cell terrain, characters, and shadows with the appropriate pocket colour.
- Clamp camera fog opacity to prevent inverted skies and white blowout.
- Restore dinosaur call responses and fish splash particles by correcting distance-calculation overflow.
- Preserve scope/binocular zoom through menu and pause transitions; night vision no longer breaks scope zoom.
- Close the area map when drawing a weapon and prevent reopening it while the weapon is raised.
- Eliminate weapon sheen shimmer from mismatched overlay/base clipping.
- Recalculate equipment debit immediately and refuse unaffordable selections; safely fall back from overdrawn saved setups.
- Preserve comments and settings not owned by the menu when saving config.cfg.

### Added
- Remember the last hunt's area, creatures, weapons, accessories, and time of day.
- OpenAL EFX preset overrides: envN_decay, envN_decayhf, envN_diffusion, and envN_reverb, with validated numeric input and safe rejection logs.
- F10 SUN tab with independent glare and sun/moon disc controls (0-2, 1=normal), reset per hunt; PgUp/PgDn cycle tabs and D dumps values.

### Changed
- Generic and Forest reverb decay defaults reduced to 1.49 seconds; other preset fields unchanged.
- Centralize menu/mode transitions to preserve overlay state consistently.
- Prominently credit Ornithomimid1 (Oli) and link the upstream Map-Amb-Demo-2 branch.
- Retain upstream MEE v1.11 in the product title and identify the project release as Modernized v1.1.6 (Windows resources: 1.1.6.0). V3 is only the ModDB label.

### Notes
- Audio overrides require a restart and OpenAL EFX. Preset 7 remains a no-op; the exposed controls do not fully disable early reflections.
- Back up config.cfg and saves before updating; preserve your config to keep personal settings.

## [v1.1.5-modernized] - 2026-09-05

This release adds optional `breathaim = TRUE` focus to non-scoped rifles and
persistent windowed/fullscreen/borderless display modes, fixes wide-FOV
terrain/water culling and arrow/projectile edge cases, improves submerged
scenery and upright sprites, and lets Observer mode start without a weapon
loadout.

ModDB label: V2. Summary of the published release.

### Fixed
- Correct wide-FOV terrain/water culling and horizon fog, including the software renderer.
- Apply the selected resolution in fullscreen/borderless modes and restore the desktop after exclusive fullscreen.
- Keep projectiles working at maximum view distance and guard against projectile-list overflow during sustained fire.
- Correct arrow/bolt orientation and prevent stuck bolts rotating with the camera.
- Disable weapons in the trophy room and restore usable key defaults for fresh or foreign saves.
- Fix shared trophy/resupply ship audio, ship spawn visibility, and menu music continuing into hunts.
- Render fully submerged scenery, animate map objects in OpenGL, and keep distant sprites upright when looking up/down.
- Preserve crouch/aim behavior and keep compass/wind HUD placement consistent while aiming.
- Make maximum object detail reachable; allow observer mode without a loadout.
- Correct accessory price mapping on five-line mods, retain the NV entry with fallback art, and reject malformed menu art.

### Added
- Rifle breath-aim support via optional breathaim = TRUE in the weapon's _RES.TXT block, alongside sniper breath-focus behavior.
- Persistent windowed/exclusive/borderless display selection and documented resolution/display_mode config keys.

## [v1.1.4-modernized] - 2026-09-04

Initial public release of the modernization, built on Carnivores 2 Modder's
Engine v1.11 (credits to Ornithomimid1). Replaces Glide/Direct3D wrappers with
native OpenGL 3.3 and OpenAL audio, replaces Windows registry settings with
`config.cfg`, and adds the standalone settings menu. No original game assets
are included.

### Added
- Native OpenGL 3.3 renderer (hardware terrain, models, sky, HUD/minimap, projected character shadows)
- Standalone settings menu (`Carnivores2Menu.exe`) - FOV, view distance, object detail, FPS limiter, keybindings
- Night vision equipment with bindable key and night desaturation
- Realistic water: waves, depth fog, underwater gradient and overlay
- OpenAL audio backend with EFX reverb (dynamic OpenAL Soft loader)
- New sky rendering: sun/moon halos, horizon gradient, cloud-aware lighting
- Dynamic resolution enumeration, widescreen support, borderless fullscreen
- Configurable view distance and per-pixel distance fog
- Memory arena allocators and stability/leak fixes

### Changed
- Modernized rendering, audio, and configuration paths (config.cfg text file replaces registry)
- Restructured monolithic sources into modular directories

### Notes
- Requires the original game's HUNTDAT (no copyrighted assets included)
- Windows x86, OpenGL 3.3 for the GL renderer; software renderer fallback included
- Source licensed MIT; see LICENSE and NOTICE.md
