# Modding hunter settings (`playertable`)

Mods can override the hunter's movement speeds, sprint stamina, prone timing,
binocular zoom, and hazard/regeneration health rates by adding an optional
`playertable { ... }` block to `HUNTDAT/_RES.TXT`. If the block or any key is
omitted, the engine uses the built-in defaults.

You can test sprint and prone values live during a hunt in OpenGL using the
`Gameplay` tab of the F10 workbench (see [LIVE-WORKBENCH.md](LIVE-WORKBENCH.md)).
Press `D` in the workbench to print the active `playertable` lines to the log,
then paste them into your mod's `_RES.TXT`.

## Syntax

Put `playertable { ... }` at top level in `HUNTDAT/_RES.TXT`, one `key = value`
assignment per line, with `}` on its own closing line. Line comments starting
with `//` are ignored.

```text
playertable {
    walkSpeed = 0.30
    runSpeed = 0.70
    sprintSpeedMultiplier = 1.65
    proneSpeed = 0.12
    binocularMin = 1.5
    binocularMax = 3.0
}
```

Key matching is case-sensitive. Non-numeric values or out-of-range numbers
keep the previous value and log a diagnostic in `lenient` mode, or halt loading
under `load_mode strict`.

## Movement and stamina

Speeds are in engine units per movement step (`maxMovementSpeed` is `8.0`);
times are in milliseconds.

| Key | Default | Valid range | Notes |
|---|---:|---|---|
| `walkSpeed` | `0.30` | `0..8` | Normal walking cap (and crouch cap if `crouchSpeed` is omitted). |
| `runSpeed` | `0.70` | `0..8` | Normal running cap. |
| `sprintSpeedMultiplier` | `1.65` | `>= 1.0` | Multiplies `runSpeed` while sprinting; final sprint speed is capped at `8.0`. |
| `swimSpeed` | `0.25` | `0..8` | Movement cap while swimming. |
| `backwardSpeedMultiplier` | `1.0` | `>= 0` | Multiplies the active limit when moving backward (capped at `8.0`). |
| `acceleration` | `1.0` | `>= 0` | Forward/backward acceleration once already moving in that direction. |
| `sprintAcceleration` | `4.0` | `>= 0` | Forward acceleration while sprinting. |
| `startAndReverseAcceleration` | `4.0` | `>= 0` | Acceleration when starting from rest or reversing direction. |
| `deceleration` | `2.0` | `>= 0` | Braking rate when no forward/backward key is held. |
| `sprintStaminaDrain` | `30.0` | `>= 0` | Stamina drained per second while sprinting. |
| `sprintStaminaRecovery` | `20.0` | `>= 0` | Stamina recovered per second when idle, walking, crouched, or prone. |
| `sprintStaminaRunRecovery` | `10.0` | `>= 0` | Stamina recovered per second while running normally. |
| `sprintRecoveryDelayMs` | `600.0` | `>= 0` | Pause in ms after stopping sprint before stamina starts refilling. |
| `sprintExhaustionPercent` | `10.0` | `0..100` | Threshold below which sprinting stops (`sprintExhaustionPercent < sprintRecoveryPercent`). |
| `sprintRecoveryPercent` | `35.0` | `0..100` | Minimum stamina required to sprint again after exhaustion. |

## Stance and jumping

| Key | Default | Valid range | Notes |
|---|---:|---|---|
| `crouchSpeed` | `-1` (inherit) | `0..8` | When omitted (`< 0` internally), crouching uses `walkSpeed`. Authored values must be `0..8`. |
| `proneSpeed` | `0.12` | `0..8` | Crawl speed while prone (Modern movement mode). |
| `proneEyeHeight` | `50.0` | `16..110` | Camera height while prone (`110.0` is crouch height; `220.0` is standing). |
| `proneLowerTimeMs` | `350.0` | `>= 0` | Time in ms to drop into prone. |
| `proneRiseTimeMs` | `1500.0` | `>= 0` | Time in ms to rise from prone back to crouch or standing. |
| `jumpStrength` | `600.0` | `0..8192` | Upward jump velocity (`jumpStrength + abs(forwardSpeed) * jumpStrength`). |
| `landGravity` | `3000.0` | `1..65536` | Downward gravity acceleration on land. |

## Binoculars and health rates

Health values use the engine's internal health units per second (a full health
bar is `100000`). Fractional rates accumulate cleanly across frames regardless of
frame rate.

| Key | Default | Valid range | Notes |
|---|---:|---|---|
| `binocularMin` | `1.5` | `0.25..32` | Minimum magnification (`binocularMin <= binocularMax`). |
| `binocularMax` | `3.0` | `0.25..32` | Maximum magnification. |
| `binocularZoomRate` | `1.0` | `0..32` | Zoom speed multiplier when zooming in or out. |
| `underwaterHealthDrain` | `12000.0` | `>= 0` | Health lost per second once out of air underwater. |
| `mortalFogHealthDrain` | `64000.0` | `>= 0` | Health lost per second inside lethal (`Mortal`) fog pockets. |
| `healthRegeneration` | `4000.0` | `>= 0` | Health recovered per second when regenerating. |

## Cross-field validation

At the closing `}`, the parser verifies two pairs:

- `binocularMin <= binocularMax`
- `sprintExhaustionPercent < sprintRecoveryPercent`

If either constraint fails, `lenient` mode reverts the pair to its previous
valid values and logs a diagnostic; `load_mode strict` halts loading.

The idea of exposing hunter settings through an optional `playertable` block in
`_RES.TXT` was inspired by LastFlareZ.
