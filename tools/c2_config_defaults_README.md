# Config default completion (`c2_config_defaults.py`)

`tools/c2_config_defaults.py` checks or appends newly added `config.cfg`
options with their default values so older configs gain newer engine keys
without losing your existing settings, comments, or layout. Requires Python
3.10 or later.

Both `.vscode/copy_build.ps1` (during local deployment) and
`tools/release/make-c2-package.ps1` (when building the release ZIP's clean
default `config.cfg`) run this helper automatically. When deploying, it refuses
to touch a running game or menu rather than killing processes.

```powershell
# Dry-run: check coverage and show what keys would be added
python tools/c2_config_defaults.py E:/Games/CarnivoresLegacy/config.cfg

# Back up the file and append missing defaults
python tools/c2_config_defaults.py E:/Games/CarnivoresLegacy/config.cfg --apply

# Source check only: verify readers, reverb presets, and write buffer agree
python tools/c2_config_defaults.py --check
```

The tool extracts its defaults directly from `CreateDefaultConfig()` in
`Hunt/Game/ConfigFile.cpp` alongside the compiled FOV, object-detail, and
`gpufeatures` constants. Running `--check` verifies that every key parsed by
the engine, the menu config reader, and the F10 workbench save list is accounted
for in the template (alongside all eight active EFX reverb banks) and still fits
inside the engine's first-run write buffer.

## How existing configs are preserved

- Everything already in your `config.cfg` stays untouched byte for byte
  (comments, BOM, line endings, custom values, unknown keys, duplicate lines);
  new keys are only appended at the end.
- Keys that are already present are never overwritten, even if they hold custom
  or invalid values. Running `--apply` twice makes no extra changes.
- Before modifying an existing file, the script saves a numbered backup
  (`config.cfg.before-defaults.bak`, `.1.bak`, `.2.bak`, and so on) and refuses
  oversized, UTF-16, or NUL-padded configs without editing them. If `config.cfg`
  does not exist yet, it writes the full first-run template.
- Menu-managed keys (`resolution`, `hunt_area`, `hunt_dinos`, `hunt_weapons`,
  `hunt_utils`, `hunt_time`) are appended only as commented `#key value` examples
  so they never override your profile's saved resolution or menu picks.
- All 32 EFX reverb keys (`env0_*` through `env6_*`, plus `env8_*`) are emitted
  with their compiled defaults. Bank `7` is intentionally a dry no-op, so no keys
  are added for it. Obsolete `night_lighting` is never added, though an existing
  one in your file is left alone.

Note that this is a deployment/CLI helper rather than an automatic migration on
every game launch: the game creates a full template when `config.cfg` is missing,
and running `--apply` tops up older configs from earlier releases.

## Unit tests

```powershell
python tests/test_config_defaults.py -v
```

When building with `-DC2_BUILD_TESTS=ON` (Release presets keep tests off by
default), `Carnivores2Tests.ConfigDefaults` also runs through CTest and verifies
source-reader parity, reverb preset matches, backup safety, duplicate-key
handling, idempotence, and invalid encoding guards.
