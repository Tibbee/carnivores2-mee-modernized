# Carnivores 2 - Modder's Engine v1.11 (Modernized)

A modernized OpenGL 3.3 and OpenAL engine for **Carnivores 2 Modder's Engine
v1.11**. It replaces the old Glide and Direct3D renderers so you can play MEE
1.11 and its mods on modern Windows without wrappers, with smoother frame
rates, better lighting and audio, and optional gameplay improvements.

Download the latest build from
[GitHub Releases](https://github.com/Tibbee/carnivores2-mee-modernized/releases).
The current pre-release is `v1.1.9.3-modernized-beta` (see
[release-notes/v1.1.9.3-modernized-beta.md](release-notes/v1.1.9.3-modernized-beta.md)
for what changed and known beta limits). Full release history lives in
[CHANGELOG.md](CHANGELOG.md).

## What you need

- Windows PC (x86 or 64-bit Windows with the
  [Microsoft Visual C++ 2019-2022 (x86) Redistributable](https://aka.ms/vs/17/release/vc_redist.x86.exe)).
- An OpenGL 3.3-capable GPU (a reworked Software renderer is also included as a
  fallback).
- An existing **Carnivores 2 Modder's Engine v1.11** installation, or a mod built
  on one, supplying `HUNTDAT`. A bare 2000 retail CD install will not work
  alone because this engine reads MEE's extended `_RES.TXT` and `_MENU.TXT`
  scripts.

No original game assets are included in this repository or in any release
package. You must own Carnivores 2 and supply your own `HUNTDAT` folder. See
[NOTICE.md](NOTICE.md).

## How to install and play

1. Back up your existing `config.cfg`, `trophy*.sav`, and `trophy*.sab` files.
2. Download the latest ZIP from
   [GitHub Releases](https://github.com/Tibbee/carnivores2-mee-modernized/releases).
3. Extract the files **inside** the package folder into your MEE 1.11 game
   folder, right next to `HUNTDAT`. If you are upgrading, keep your existing
   `config.cfg` to hold onto personal settings.
4. Run `Carnivores2Menu.exe` and pick **OpenGL** (or **Software**) in the
   options menu.

Existing MEE 1.11 mods, scripts, and trophy profiles stay compatible.

## What's improved

- Glide and Direct3D wrappers are gone. OpenGL 3.3 draws terrain and water on
  the GPU, projects shadows onto terrain relief, and samples sun occlusion
  asynchronously. Software rendering is still built and maintained as a working
  fallback.
- Pocket fog follows terrain relief per tile instead of turning into a flat
  grey wall when you step inside. Underwater views get proper colour, depth
  fog, and surface waves that fade out cleanly at the shore, and clouds stay put
  instead of swimming when you turn.
- Night hunts use moonlit lighting that keeps silhouettes readable. You can buy
  a flashlight that brings colour back inside its beam, or switch on redesigned
  phosphor night vision goggles whose colour tint and grain you can tune.
- Modern movement adds sprint with stamina, crouch, and prone alongside the
  Classic walk/run toggle, plus breath-hold scope zoom.
- Dinosaurs react to where they actually saw or heard you rather than homing in
  on your live position forever, with finite alert timers and optional
  experimental sight, rear blind spots, and movement hearing.
- Audio runs through OpenAL with tunable environmental reverb. Water and dry
  land footsteps behave properly on bridges and after long Windows uptimes,
  rosters can grow far past 128 entries, and long-standing crashes and memory
  leaks are fixed.

## Useful keys and settings

On first launch, the game generates `config.cfg` beside the executables. You
can edit it in any text editor to change options like Modern vs. Classic
movement (`movement_mode modern`), experimental dinosaur senses
(`sight_overhaul 1`, `hearing_overhaul 1`), night brightness, or the FPS cap.
See [docs/DEBUGGING.md](docs/DEBUGGING.md) for the full key list.

| Key | Action |
|---|---|
| `F10` | Open the live tuning menu in-game (fog, water, sky, night/night vision, flashlight, audio reverb, and movement preview in OpenGL; legacy 3-tab text panel in Software). |
| `F12` | Save a screenshot. |
| `F9` | Quit the current hunt cleanly. |

If a hunt crashes or behaves oddly, check `carnivor.log` and `render.log` next
to the executable and open an issue on GitHub with your version, mod or map,
renderer, and steps to reproduce.

## For modders and developers

Guides for building from source, tuning visuals, and authoring mod scripts live
in `docs/`:

- [docs/BUILDING.md](docs/BUILDING.md): build presets (CMake, MSVC x86, Ninja),
  running tests, PGO, and packaging releases
- [docs/LIVE-WORKBENCH.md](docs/LIVE-WORKBENCH.md): OpenGL F10 workbench tabs,
  collision X-ray, and saving edits to `config.cfg`
- [docs/NIGHT-LIGHTING.md](docs/NIGHT-LIGHTING.md): Moonlit night, flashlight,
  and night-vision phosphor settings
- [docs/DEBUGGING.md](docs/DEBUGGING.md): all `config.cfg` options, `ai_logging`,
  `F11` perf capture, and `HUNTDAT` validation scripts
- [docs/MODDING-PLAYER.md](docs/MODDING-PLAYER.md): optional `playertable`
  hunter movement, stamina, prone, binocular, and health settings in `_RES.TXT`
- [docs/MODDING-SHOP.md](docs/MODDING-SHOP.md): customizing equipment prices,
  icons, and descriptions in `_MENU.TXT`
- [docs/MODDING-ROSTER.md](docs/MODDING-ROSTER.md): dynamic character roster
  authoring and capacity limits
- [CHANGELOG.md](CHANGELOG.md): full release-by-release change history
- [NOTICE.md](NOTICE.md): upstream credits, base commit, and third-party
  licences

## Credits and licence

Carnivores 2 and its assets are © 2000 Action Forms / WizardWorks /
Infogrames. This repository contains none of them.

This fork builds on the **Carnivores 2 Modder's Edition Engine** by
[Ornithomimid1 (Oli)](https://github.com/Ornithomimid1) and upstream
contributors, whose work provides the modding foundation this project stands
on. The standalone menu comes from
[Carn2-Menu](https://github.com/carnivores-cpe/Carn2-Menu). Please credit them
and link to the upstream project:
[carnivores-cpe/Carnivores-CPE](https://github.com/carnivores-cpe/Carnivores-CPE/tree/Map-Amb-Demo-2).
That branch evolves on its own and this fork does not track it.

The modernization work in this repository is © 2026 Tibor Harsányi
(StriderTibe) and is licensed under the Mozilla Public License 2.0 (MPL-2.0);
see [LICENSE](LICENSE). Earlier releases through `v1.1.9.2` were MIT licensed.
This license covers only the modernization work, not the original game,
upstream MEE code, or the third-party components listed in
[NOTICE.md](NOTICE.md).
