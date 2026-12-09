# Character definitions and the dynamic roster

Dynamic roster storage landed in `v1.1.9.2-modernized-beta`, and
`v1.1.9.2-modernized-beta-hotfix` doubled its x86 Release/Shipping metadata
budget from 64 to **128 MiB**. That allows up to **3,667 definitions** in x86
Release/Shipping builds (128 MiB divided by `2 * 18,300` bytes per definition,
rounded down; the 3,668th is rejected, while x86 Debug allows 3,616 because its
metadata structs are larger).

Instead of capping the roster to a hardcoded 128-entry array, the engine allocates
character-definition storage based on how many entries are actually present in
`HUNTDAT/_RES.TXT`. Stock-sized mods do not reserve 128 MiB at startup, and
larger rosters scale cleanly past 256 or 512 entries (automated asset-backed
regression tests cover 513 definitions).

Keep in mind that the metadata ceiling does not lift every other limit in the
engine. A roster where every single species generates its own pack can still run
into the 1,024-entry pack-type table first, and the 16 MiB `_RES.TXT` file cap,
256 live-character cap, 128 AI families, 128 trophy display slots, and the menu's
32-bit launch masks still apply.

## What counts as a definition

Every outer block inside a `characters` section counts once: the hunter, ambient
wildlife, fish, huntable dinosaurs, and variants. Duplicate names or shared
model paths still count as separate definitions. Nested animation, spawn,
`overwrite`, and `addition` blocks belong to their parent entry and do not add
to the count, and spawning multiple live animals from one definition uses only
that one definition.

Definitions keep zero-based script-order IDs. Always leave the hunter first and
append new species or variants at the end if existing trophy saves still need to
match their original animals. Inserting, removing, or reordering earlier entries
shifts those script IDs and changes what old trophy files point to.

## Memory budget and lifetimes

The roster grows as `_RES.TXT` is parsed, then freezes its model-record array
before placing creatures so live animal pointers stay valid throughout the hunt.
Definitions cannot be resized or reloaded mid-hunt, and only definitions used by
the hunt load their models and sounds into memory (released on shutdown).

Safety bounds stay enforced in both loading modes: `lenient` recovers safe field
values with a log note, while invalid allocations or memory bounds still halt
cleanly. The 128 MiB metadata estimate covers definition records and growth
room; textures, animations, and sounds still live inside the 32-bit process
address space alongside everything else (note that `v1.1.9.3` enables Large
Address Aware for extra headroom on 64-bit Windows). Parser tests verify the full
3,667 ceiling and clean rejection of entry 3,668, while full asset-backed
testing covers up to 513 definitions.

## Unchanged engine caps

- **Live animals:** 256 active instances per hunt.
- **Packs and spawns:** 1,024 pack types, 32 members per pack, and 32 spawn-info
  entries per definition (spawn-group link lists themselves are now dynamic).
- **Trophy Room:** 128 display/save slots (trophy-group membership lists are
  dynamic).
- **Menu and AI:** 128 AI families, menu selection masks, category mappings,
  and unique call sounds/icons.
- **Survival mode:** existing wave list slots, though they can now reference
  character IDs above 127.

## Testing a large roster

Use `tools/c2_roster_fixture.py SOURCE OUTPUT --count 513` to build a synthetic
test `_RES.TXT` from an existing install's Moschops assets. It leaves the source
script untouched, preserves original IDs, and spreads the copied group across
ambient spawns so high IDs show up quickly in a test hunt (it is a test
generator, not a template for finished mods).

For deeper checks from a source checkout:

- `tests/roster_deployed_probe.ps1` temporarily swaps a fixture into a test
  install to run an asset-backed hidden OpenGL check while backing up and
  restoring config, saves, and scripts. It requires an instrumented
  `GL_PERF_HOOKS=ON` build rather than Shipping; inspect the script before
  running.
- The parser suite includes `RosterIntegration.InstalledResourceScript`, which
  can validate a game directory's real `_RES.TXT` when run with
  `C2_ROSTER_PROBE=1` and `GTEST_FILTER` set in the environment (use environment
  variables rather than CLI flags so the legacy command-line reader does not see
  GTest arguments).
