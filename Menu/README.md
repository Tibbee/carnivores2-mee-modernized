# Carnivores 2 Menu

Standalone launcher / menu executable for **Carnivores 2 Modder's Engine**, replacing `StartLegacy.exe`.

**_Derived from [C2MenuAttempt](https://github.com/carnivores-cpe/Carn2-Menu)._**

---

## What this is

- A **Windows GDI** application
- Reads game data from `HUNTDAT/`
- Saves / loads **trophy profiles** (`trophy00.sav`, …)
- Launches the appropriate renderer exe (`.ren`) with command-line params

## How to run

1. Copy the menu exe beside your `HUNTDAT/` folder.
2. Make sure the chosen renderer `.ren` is either on PATH or in the same folder.
3. Run `Carnivores2Menu.exe`.

## Implemented features

| Feature | Status | Notes |
|---|---|---|
| `_RES.TXT` C2ME block skipping (`overwrite{}`, etc.) | ✅ | Also parses `playertable` compatibility safely |
| Audio feedback (ambient, hover, click) | ✅ | OpenAL Soft or DirectSound |
| Save-on-quit & `wep=0` unarmed sessions | ✅ | Trophy room and observer mode launch with `wep=0` |
| `.c2map` custom map discovery | ✅ | |
| Custom shop rows (`accessories{}`, `accessory_icons{}`, `accessory_descriptions{}`, `accessory_prices{}`) | ✅ | See [MODDING-SHOP.md](../docs/MODDING-SHOP.md) |
| Classic / Modern movement keybindings UI | ✅ | Adapts Walk/Prone/Sprint bindings to `movement_mode` |
| FOV slider and display mode options | ✅ | Stored in `config.cfg` |
| Last-hunt setup persistence (`hunt_*` in `config.cfg`) | ✅ | Restores area, dinos, weapons, utilities, time |
| TrophyLoad/TrophySave bool overflow fix | ✅ | |
| Resolution index remapping (`StartLegacy` compat) | ✅ | |
| Renderer persistence across launches | ✅ | |
| TGA slider art | ❌ | Not used |

## Known compatibility notes

- `Menu/ScriptParse.cpp` handles vanilla Carnivores 2 `_RES.TXT` and MEE `_MENU.TXT` extensions (`overwrite{}`, `accessories{}`, `accessory_icons{}`, `accessory_descriptions{}`, `accessory_prices{}`, `prices{}`), and skips C2ME character sub-blocks cleanly.
- Audio selection covers the two supported backends: DirectSound and OpenAL Soft (ambient menu music, hover, and click sounds).
- `config.cfg` stores extended settings (FOV, display mode, FPS limit, `movement_mode`, last-hunt selections, and renderer choice) not present in the legacy binary trophy format.
- Trophy room and observer mode intentionally launch unarmed (`wep=0`).

## Targets / outputs

- Executable name: `Carnivores2Menu.exe`
- Produced by the `Carnivores2Menu` cmake target via the `menu-release` preset
- 32-bit (`Win32`) only
- Fastest build: `cmake --build --preset menu-release`

---

## See also

- **../CHANGELOG.md** - user-facing release history

The menu was originally adapted from `C2MenuAttempt/` (a community effort, gitignored and not part of the tracked source). The current `Menu/` directory is the live implementation.
