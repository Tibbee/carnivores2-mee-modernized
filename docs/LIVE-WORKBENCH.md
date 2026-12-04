# Live modder workbench: tagged beta and later main additions

OpenGL only. The v1.1.9.2 Beta release notes include the F10 workbench, Water
controls and recognized-key `config.cfg` save review; the Beta Hotfix notes
carry the beta features forward. The tagged source includes the workbench
integration, collision preview and save-path commits (`38efa89`, `4968573`,
`c80702d`, `b75a3a1`). The beta remains a pre-release, not evidence that every
panel or scenario has full owner acceptance.

This guide also describes later local `main` behavior that is outside the
hotfix tag: movement controls and shader-value saves (`45b9fcc`), followed by
the tunable night-vision pass (`49f91e2`). The recorded October Shipping
preview/deployment below remains local evidence for that build, not verification
of current `main` or of package contents. Software keeps the original F10 text
panel. The separate MEE 1.2 migration is not required.

The October 9 delivery record documents deployment of the combined build to
`E:/Games/CarnivoresLegacy`; the installed bytes have not been rechecked for this
guide. The build (`598924f` collision checkpoint, Audio `75db99a`, Collision
inspection `e931f13`, lifecycle isolation `201ffd8`) preserved all 639 protected
files. Its
[delivery record](../../CarnivoresDoc/working/sessions/c2-workbench-audio-collision-2026-10-09.md)
remains the integration/deployment evidence. New listening/real-map visual
acceptance remains separate from the merged state. Source and builds live in
`Carnivores2MEE1.11/` on `main`; the temporary sibling worktree was removed at
owner request and its evidence is archived.

## Quick start

- **F10:** open/close the compact floating inspector.
- **UI mode:** mouse and keyboard belong to the tool, including outside its panel.
- **F8:** switch to Test scene for normal movement/look; F8 or Escape returns to UI.
- Choose Fog, Waves, Water, Sun, Night, Beam, Audio, Collision or Gameplay. Drag a slider, or type an
  exact number and press Enter. Rejected text never replaces the previous valid runtime value.
- Reset restores the captured loaded value. Compare loaded previews the baseline
  without deleting edits; Return to edited restores them. One drag is one undo.
- Undo/Redo buttons or Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z when no widget is active.
  A focused text box keeps its own text-editing undo.
- Help shows actual parameter keys, bounds, units and effects; Changes lists edits.
- Dump runtime to log or D (when no widget is active) keeps the legacy dump workflow.
- UI scale changes readability; the window can move/collapse and scroll.

**The hunt is not paused.** Creatures, water, physics, recoil and underwater damage
continue. Edit in a safe scene. Test mode does not automatically unpause a hunt.
Scope/map/pause remain game states, not workbench modes. Escape in UI ends an
active interaction/focus first, otherwise closes the panel.

Held keys/buttons must be released before they can become fresh gameplay actions
following ownership changes. Focus loss returns an open Test session to UI;
closing and renderer recreation retain applied edits. Hunt restart restores
the configured shader values and the gameplay values loaded from `_RES.TXT`,
then starts a new baseline and history.
Invalid diagnostic state cannot prevent these ordinary legacy hunt resets.
Atmosphere previews return to their captured configured values when the snapshot
is still owned; new external/config values are not overwritten during restart.

## Night, beam and scene context

Night adds world brightness/desaturation, sky brightness, moon RGB brightness,
halo strength, and nine night-vision presentation controls: luminance gain,
shadow lift, halation, grain, vignette, scanlines, and a phosphor tint colour
picker. The world/sky rows apply
during night hunts; the NV rows only change the screen while night vision is
toggled on. All of them apply live and save under their `night_*` loader keys.
Beam adds intensity, reach and ordered cone angles,
plus a linear-RGB tint picker (Ctrl-click a channel for exact entry).

Integer settings reject fractions, rather than silently rounding. Inner cone
must stay at least one degree below outer; sliders respect the pair and exact
entry rejects invalid pairs. Tint edits/reset/compare/history cover RGB together.
Beam preview requires purchased equipment, switch on and a living hunter; the
workbench never grants equipment. No obsolete Classic/Moonlit selector is added.

Water exposes the two existing config-backed water settings:
`water_wave_fade_rings` (distance over which the wave displacement fades to
zero before the legacy cutoff; 0 restores the hard cutoff) and `water_mipmap`
(software renderer only; 1 uses the distance mip chain, 0 keeps legacy
full-resolution water). Both are integer settings and both save through the
workbench review; `water_mipmap` has no visible effect under OpenGL.

Expand Scene context for read-only project/time/renderer, underwater/pocket-fog,
requested audio environment and equipment state. Environment is the control-state
request, not confirmation from the audio backend. Booleans/time are not editable.

## Audio / Environment (2026-10-09 source checkpoint)

Audio has a prominent read-only live scene/backend status card, separate from the
**PRESET EDITOR / manual selection** section. The preset selector never follows
scene changes; **Edit scene-requested preset** is the explicit shortcut to that bank.
It changes the editor only, not the gameplay environment.
Audio shows backend request/application/capability separately from Scene context.
Select a bank to edit decay, HF decay ratio, diffusion and integer late-reverb mB;
this does not force the gameplay environment. Bank 7 is dry/read-only and inactive/
unsupported backends disable tuning. Reset bank/group, history and comparison use
loaded config values. Active-bank edits refresh checked EFX without restarting loops.
Expand Voices/ambient for <=10 Hz observations: playback validity, configured gain,
relative/world position, listener distance and fade. Gain is not final audible volume.
Legacy/inactive states stay explicitly unknown. No automatic audition; a file
write happens only through the panel's explicit save review below.

Four build/test presets pass; new listening/owner acceptance remains pending.
Collision inspection is implemented in the following independent source checkpoint.
New panels require their own listening/visual acceptance; October 8 acceptance remains
for the previous visual controls/input and combined collision engine.

## Collision inspection

Select a nearby placement from the clamped 9 x 9 list (maximum 81 candidates).
Placements validate the actual loaded model slot, not `OCount` (which is scratch
state for internal records of the last loaded model). The inspector copies up to
eight actual loaded ofBOUND slots and displays IDs,
flags, placement/rotation, extents and independent plane gradients. Legacy circle/
square policies are labelled without invented fitted boxes. Nothing is refitted.
Selected eligible planes are separate from resolved neighborhood floor/ceiling
queries; map-edge/reload-unsafe queries are unavailable. Ceiling includes the
engine terrain +20480 fallback, not proof of a physical roof.

Selected X-ray is default-off: green footprint at object origin, gold top, blue
underside, grey connecting edges. Optional magenta is the collision wall +2 margin.
Loaded padding is already present; no second +72 is added. Projection follows the
existing camera and clips near plane/viewport. It is explicitly not depth-tested.
F8 Test may retain the overlay; stale session/cell/object/nearby selection clears.
Closed/collapsed skips scans/projection. No physics, picking, pause or map writes.

## Saving to config.cfg

The **Save to config.cfg** section can persist Fog, Waves, Sun, Night, Beam
including RGB tint, Audio, and Water settings. For example, setting **Sun
glare** to zero saves `sun_glare 0` and disables the fullscreen daytime wash
on later launches. **Review changes** shows the resolved path and the old
and new values. Use **Save to config.cfg** and **Confirm write** to save.
The writer only changes the edited keys' value tokens. Comments, unknown keys,
duplicate earlier lines and every terminator survive byte for byte. A numbered
`config.cfg.before-workbench.bak` snapshot is kept beside the file, and a
refused save leaves the original untouched and no litter behind. The values
take effect from disk on the **next launch**. Shader sliders already apply
live during editing.

## Gameplay preview

**Gameplay** exposes sprint speed and acceleration, stamina rates and
thresholds, crawl speed, prone eye height, and the two prone transition times.
Use **F8** to try a change. **D** dumps the current `playertable` values to
the log. Copy the lines you want into the hunt's existing `playertable`
block in `HUNTDAT/_RES.TXT`.
Sprint and Prone previews take effect in hunts using `movement_mode modern`.

## Owner acceptance and performance

On 2026-10-08 the owner confirmed all the discussed gameplay acceptance checks
were completed, including editing/focus/lifecycle and Night/Beam/collision checks.
This is owner-reported acceptance, not assistant-observed testing. The
[performance tools](../tools/perf/README.md) were subsequently exercised in an
owner-authorized hidden/silent series on 2026-10-09 against collision/audio main
without the workbench. Captures/modes validate, but several-ms closed drift exceeds
the estimated +0.311 ms UI cost; stable overhead/foreground timing remain unresolved.
Precache stays ~1.9 ms. That series did not replace the installed preview. Hidden GPU/widget tests
and hidden captures are not foreground gameplay FPS/input-latency evidence.

[Canonical behavior](../../CarnivoresDoc/architecture/live-modder-workbench.md)
· [combined verification/deployment](../../CarnivoresDoc/working/sessions/c2-workbench-integration-2026-10-08.md)
