# Localization module

`mcg-localization` version 1 imports a self-describing ZIP and prepares a private run directory.
The portable C++17 library uses miniz, nlohmann/json and PicoSHA2. It does not initialize SDL.

- `Package::Import(zip, cache, error)` validates the archive and every resource hash. Its result is immutable.
- `Package::PrepareRun(runs, error)` copies a package into a fresh writable run, publishing `prepared.json` last.
- `ActivatePrepared(directory, error)` loads that directory for `--localization`. No ZIP work occurs in the engine.
- Relative PKK/SOL/MPK files are writable within a run, including files absent from the package. Deletion markers
  prevent fallback to lower copies. Recreating a file makes it visible. SAV and persistent settings bypass this layer.
- The host owns run lifetime: never reuse a run for a new engine or remove it while an engine is using it.

The initial importer and Unicode/MCZ4 text integration were adapted from the separately supplied
MechCommanderRedux-Localization PC source. Android lifecycle and session-file routing follow this port's contract;
the PC launcher's user-directory policy was not imported. Windows builds are outside this iteration.

Run independent package tests with CMake using this folder as the source. `localization_test` optionally accepts
an external ZIP to verify compatibility; it never bundles or distributes that ZIP. Engine-backed tests are targets
of `src/android/CMakeLists.txt`, with disposable game data supplied at runtime.

Package authoring instructions: [mcg-localization-pack](../../skills/mcg-localization-pack/SKILL.md).
Android process lifetime and validation: [Android localization](../android/LOCALIZATION.md).

Dependencies and preserved notices:

- [nlohmann/json](https://github.com/nlohmann/json), 3.11.3: `third_party/json/LICENSE.MIT`.
- [PicoSHA2](https://github.com/okdshin/PicoSHA2): `third_party/picosha2/LICENSE`.
- [miniz](https://github.com/richgel999/miniz), existing vendored 3.0.2: `../lib/miniz-3.0.2/LICENSE`.

No font, translation package or original game resource is included.
