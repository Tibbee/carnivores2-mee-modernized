# Carnivores 2 Menu (`Carnivores2Menu.exe`)

Standalone 32-bit Windows GDI launcher for **Carnivores 2 Modder's Engine**,
replacing `StartLegacy.exe`. Derived from
[Carn2-Menu](https://github.com/carnivores-cpe/Carn2-Menu).

## Running it

Put `Carnivores2Menu.exe` in your game folder next to `HUNTDAT/` and the
engine binaries (`v_gl.ren` and `v_soft.ren`), then launch `Carnivores2Menu.exe`.

## What it handles

- **Profiles and trophy saves:** loads and saves `trophy*.sav` and `.sab`
  profiles (fixing legacy boolean overflows on load and save, and working cleanly
  at double-digit profile slots `10+`), including double-click profile login.
- **Mod scripts and map discovery:** reads vanilla and MEE `_RES.TXT` and
  `_MENU.TXT` scripts (skipping C2ME sub-blocks and `playertable` cleanly),
  discovers `.c2map` descriptors in `HUNTDAT/AREAS`, and supports named
  equipment shop overrides via `accessories`, `accessory_icons`,
  `accessory_descriptions`, and `accessory_prices` (see
  [customizing the equipment shop](../docs/MODDING-SHOP.md)).
- **Video, bindings, and `config.cfg`:** stores FOV, display mode, FPS limit,
  active `movement_mode` (hiding or showing Walk/Prone/Sprint bindings to match),
  chosen renderer (`v_gl.ren` or `v_soft.ren`), and last-launched hunt options
  (`hunt_*`) in `config.cfg`, mapping legacy resolution indices while preserving
  comments and keys it does not own.
- **Audio feedback:** plays menu hover, click, and background music via OpenAL
  Soft or DirectSound, keeping music running across submenus and silencing it when
  launching a hunt or the Trophy Room.
- **Unarmed launches and validation:** launches Trophy Room and Observer
  sessions cleanly with `wep=0`, checks that area and Trophy Room `.map`/`.rsc`
  pairs exist before starting, and logs launcher activity to `menu.log`.

Note that TGA slider art is unused in this GDI menu, and custom `config.cfg`
values sit alongside (rather than inside) the legacy binary trophy save format.

## Building from source

`Carnivores2Menu.exe` is built as a 32-bit (`Win32`) executable by the
`Carnivores2Menu` CMake target (or included automatically in
`ogl-release-shipping`):

```powershell
cmake --build --preset menu-release
```

See [../CHANGELOG.md](../CHANGELOG.md) for version history and
[../docs/BUILDING.md](../docs/BUILDING.md) for x86 build setup.
