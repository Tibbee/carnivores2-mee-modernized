# Live modder workbench (OpenGL)

OpenGL only (`F10`). Includes live tuning tabs for Fog, Waves, Water, Sun,
Night/Night Vision, Beam, Audio, Collision, and Gameplay, plus safe `config.cfg`
saving. Software builds keep the legacy three-tab F10 text panel.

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

## Audio / Environment

Audio shows a read-only live scene/backend status card separate from the
**PRESET EDITOR / manual selection** section. The preset selector never follows
scene changes automatically; use **Edit scene-requested preset** to jump to the
active bank. That changes only the editor target, not the gameplay environment.
Backend request, application, and capability states are shown separately from
Scene context.

Select a bank to edit decay, HF decay ratio, diffusion, and integer late-reverb
mB. Bank 7 is dry and read-only, and inactive or unsupported audio backends
disable tuning. Reset, undo/redo history, and comparison use the loaded config
values, and edits to the active bank refresh EFX without restarting looping
sounds. Expand **Voices / ambient** for live playback validity, configured gain,
relative/world position, listener distance, and fade (gain here is not final
audible volume). Config changes write only when confirmed through the save
review panel below.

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
Use **F8** to try a change and **D** to dump the current `playertable` values
to the log, then copy the lines you want into the hunt's `playertable` block in
`HUNTDAT/_RES.TXT` (see [modding hunter settings](MODDING-PLAYER.md) for
every supported key and valid range). Sprint and prone previews apply in hunts
using `movement_mode modern`.
