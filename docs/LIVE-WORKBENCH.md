# Live modder workbench (OpenGL)

Press `F10` in the OpenGL renderer to open a floating tuning window inside the
running hunt. It provides nine tabs covering Fog, Waves, Water, Sun,
Night / Night Vision, Beam, Audio, Collision, and Gameplay, and lets you write
changed config settings directly to `config.cfg`. Software builds keep the
older three-tab text overlay instead.

## Using the workbench

Stand somewhere safe before pressing `F10`. Opening the workbench does not pause
the simulation, so dinosaurs, water, recoil, and underwater damage keep running
while you tune.

While the panel is open, mouse and keyboard input goes to the workbench UI.
Press `F8` to switch to Test mode and walk around with your live changes, then
press `F8` or `Esc` to return input to the panel. Pressing `Esc` in UI mode
clears an active text edit first, or closes the workbench if nothing is focused.
Switching focus back to the game requires releasing any keys or mouse buttons
before they trigger gameplay actions again, and losing window focus drops an
open Test session back to UI mode.

Drag any slider, or click a field to type an exact number and press `Enter`. If
you enter something invalid, the field keeps its previous working value. Across
the sliders and buttons:

- **Reset** puts a parameter back to the value loaded at hunt start, and
  **Compare loaded** lets you toggle between that starting baseline and your
  unsaved edits without throwing them away.
- **Ctrl+Z** and **Ctrl+Y** (or **Ctrl+Shift+Z**) undo and redo edits when no
  text box has focus, treating each slider drag as a single step. Focused text
  inputs keep standard text undo.
- **Help** shows exact parameter keys, bounds, units, and what each setting
  does, while **Changes** lists everything you modified in the current session.
- **D** (when no input box is focused) writes the active shader settings and
  `playertable` lines to the log, matching the older workflow.

Your live edits stay active if you close and reopen the panel or recreate the
renderer window. Starting a fresh hunt resets shader and `playertable` values
back to what is on disk and starts a clean undo history.

## Night, beam, water, and scene context

The **Night** tab covers Moonlit world brightness, night desaturation, sky
brightness, moon-disc RGB brightness, moon halo strength, and all nine controls
for the fullscreen night-vision phosphor pass: luminance gain, shadow lift,
bloom, grain, vignette, scanlines, and an RGB **Phosphor tint** colour picker.
The Moonlit sliders only affect night hunts, and the night-vision controls only
show up while night vision is toggled on. All of them update immediately and
save under their `night_*` keys in `config.cfg`.

The **Beam** tab adjusts flashlight intensity, range, inner and outer cone
angles, and a linear-RGB tint picker (`Ctrl`-click a colour channel to type an
exact value). Integer settings reject fractional input rather than rounding
behind your back, and sliders keep the inner cone at least one degree smaller
than the outer cone. To preview beam changes, start the hunt with the
Flashlight selected and switched on while alive; the workbench never grants
equipment.

The **Water** tab exposes `water_wave_fade_rings` (how many outer rings smoothly
fade wave height to zero before the cutoff, with `0` restoring the hard edge)
and `water_mipmap` (used only by the Software renderer; it has no visible effect
in OpenGL). Both are whole integers and save through the review panel.

You can also expand **Scene context** to see read-only status for the loaded
area, time of day, renderer, underwater/pocket-fog state, requested audio
environment, and active equipment. That environment line shows what the game
is currently requesting, not confirmation from the audio driver.

## Audio and reverb presets

The **Audio** tab separates its read-only live driver/scene card from the
preset editor below it. Changing areas or diving underwater does not yank the
editor away from the bank you are currently adjusting; click **Edit
scene-requested preset** when you want to jump to whichever bank the hunter is
in right now.

Pick any active bank (`0` through `6`, or `8` for underwater) to tune decay time,
high-frequency decay ratio, diffusion, and late-reverb level in mB. Bank `7` is
intentionally dry and read-only, and controls disable cleanly if OpenAL EFX is
unavailable. Edits to whichever bank is currently playing update EFX live
without restarting looping sounds. Expanding **Voices / ambient** shows live
playback validity, configured gain, world position, distance from the listener,
and fade state (note that voice gain here is the source weight, not final speaker
volume).

## Collision inspection

The **Collision** tab lets you inspect static object bounds around the hunter by
picking from nearby placements in a clamped 9x9 cell neighborhood (up to 81
candidates). It reads up to eight loaded `ofBOUND` slots per object and shows
their slot IDs, flags, world rotation and extents, and independent top/bottom
plane gradients. Legacy circle and square bounds are shown as-is without
inventing fitted boxes.

Selected object planes are displayed alongside the resolved floor and ceiling
queries at your feet (note that a high ceiling readout can come from the
engine's terrain `+20480` fallback rather than a physical roof above you). Near
map edges or during reloads, neighborhood queries pause cleanly.

If you turn on the optional **Selected X-ray** overlay, the renderer draws a
non-depth-tested wireframe over the scene: green for the footprint at object
origin, gold for the top plane, blue for the underside, grey for connecting
edges, and optional magenta for the `+2` collision wall margin. The X-ray skips
all scans and drawing whenever the workbench is closed or collapsed, and never
modifies physics or map files.

## Saving to `config.cfg`

When you are ready to keep your Fog, Waves, Sun, Night, Beam (including RGB
tint), Audio, or Water adjustments, expand **Review changes** to inspect the
resolved config path alongside every old and new value, then click **Save to
config.cfg** and **Confirm write**.

The writer updates only the value tokens for the keys you changed. Everything
else in `config.cfg` (comments, formatting, line endings, unknown keys, even
duplicate lines) stays intact byte for byte. Before writing, it saves a
numbered `config.cfg.before-workbench.bak` snapshot next to the file, and a
cancelled or failed save leaves the original untouched. Your shader and audio
sliders already run live while tuning; saving writes them so they load again on
the next launch.

## Gameplay preview

The **Gameplay** tab lets you test Modern movement tuning on the fly, including
sprint speed and acceleration, stamina drain and recovery rates, delay and
exhaustion thresholds, prone crawl speed, prone camera eye height, and lowering
or rising times. Sprint and prone changes take effect when `movement_mode` is
set to `modern`. Press `F8` to try how the new values feel, then press `D` in
the editor to dump ready-to-copy `playertable` lines into the log so you can
paste them into your mod's `HUNTDAT/_RES.TXT` (see
[modding hunter settings](MODDING-PLAYER.md)).
