# Customizing the equipment shop

Mods can override prices, icons, and descriptions for the **seven built-in
equipment rows** in `HUNTDAT/_MENU.TXT`. These hooks customize existing rows;
they do not add new equipment slots, rename rows, or create new engine
abilities. (Requires `Carnivores2Menu.exe` from `v1.1.9.2+`.)

Back up `HUNTDAT/_MENU.TXT` before making changes, and do **not** put these
blocks inside `_RES.TXT`: the engine parses `_MENU.TXT` separately, and placing
menu-only sections in `_RES.TXT` can stop resource loading early.

## Example `_MENU.TXT` shop tail

Keep your existing weapons, characters, and positional `prices` sections at the
top of `_MENU.TXT`, then replace the closing `accessories` block and final dot
with a tail like this (pointing paths to files your mod provides, or omitting
blocks you do not need):

```text
accessories
{
    camo = 0.85
    radar = 0.70
    scent = 0.80
    double = 1.0
    tranq = 1.25
    observe = 1.0
}
.
accessory_icons
{
    flashlight = 'huntdat/menu/pics/my_flashlight.tga'
    scent = 'huntdat/menu/pics/my_scent.tga'
}
.
accessory_descriptions
{
    flashlight = 'huntdat/menu/txt/my_flashlight.nfo'
}
.
accessory_prices
{
    flashlight = 25
    nightvision = 45
    tranq = 60
}
.
.
```

Be careful with the dots: **braces do not end accessory blocks**. Both the old
`accessories` score block and each new `accessory_*` block read until a single
`.` at **column zero**. The two dots at the bottom above close `accessory_prices`
and then close the file itself. Forgetting the dot after `accessories` causes
that reader to swallow the next block. Block names (`accessory_icons`,
`accessory_descriptions`, `accessory_prices`) are lowercase and case-sensitive,
and assignments must live on lines inside the braces rather than on the header
line.

## Supported keys and aliases

| Canonical key | Display-name alias |
|---|---|
| `camo` | `Camouflage` |
| `radar` | `Radar` |
| `scent` | `Cover scent` |
| `double` | `Double ammo` |
| `nightvision` | `Night vision` |
| `tranq` | `Tranquilizers` |
| `flashlight` | `Flashlight` |

Inside the new `accessory_*` blocks, key matching ignores letter case, spaces,
tabs, hyphens, and underscores, and allows single quotes such as
`'Cover scent'`. Canonical keys take priority over display-name aliases and
legacy command aliases (such as `tranq -tranquilizer`), and later valid lines
override earlier ones for the same key. `observe` / `Observer` works **only in
`accessory_descriptions`**, not for prices or icons. The older `accessories`
score-multiplier block still uses literal key matching.

## Setup budget vs. score multipliers

A price in `accessory_prices` overrides that row's positional `acces` entry (or
built-in default) without shifting any other slots, so five-, six-, and
seven-line legacy `acces` tables keep working normally.

Prices accept unquoted whole integers from `0` through `2147483647` (`0` and
`-0` mean free). Fractions, negative values, quoted strings, and oversized
numbers are logged and ignored in `lenient` mode, or rejected in strict mode.
Selecting equipment **reserves part of your hunt setup budget** rather than
permanently deducting score from your profile; hunt-end score multipliers in the
`accessories` block are a separate calculation and stay independent.

## Icons, text files, and comments

- **Icons:** supply uncompressed truecolor 16-bit TGA images with no palette and
  bottom-left origin. Stock equipment panels measure 741x214 and draw at native
  pixels without scaling (content extending past the 800x600 screen from `(38,
  73)` clips safely; full-screen menu backgrounds must stay 800x600). If an
  icon redirect points to a missing or unreadable file, that row shows an empty
  icon box instead of falling back.
- **Descriptions:** use plain game-compatible text (ASCII works best) formatted
  with one line per row, staying under roughly 48 characters per line since there
  is no word wrapping. Missing redirects fall back to the default `.nfo` or
  built-in text for night vision and flashlight, while an intentionally empty
  file leaves the box blank.
- **Paths and comments:** put game-relative paths in single quotes. Outside
  quotes in the new blocks, `#`, `;`, and `//` start comments (quoted filenames
  containing `#` stay intact). Logical lines inside the new blocks cap at 4,096
  characters.

Runtime missing-artwork warnings stay nonfatal even under `load_mode strict`,
which guards numeric script errors rather than optional menu artwork.

## Validate before shipping

From the engine repository root, run the read-only asset checker against a test
install of your mod:

```powershell
pwsh tools/check_mod_assets.ps1 -GameDir 'C:/Games/MyMod'
pwsh tools/check_mod_assets.ps1 -GameDir 'C:/Games/MyMod' -Strict
```

It modifies no files and checks your prices, block placement, target names, TGA
pixel format/origin/size, and line lengths in description files (`-Strict` fails
on warnings as well as errors). Pair it with `tools/check_huntdat.ps1` to
check `.map`/`.rsc` pairs and model paths, then test in a backed-up or
disposable game folder so test runs do not overwrite your personal saves or
`config.cfg`.
