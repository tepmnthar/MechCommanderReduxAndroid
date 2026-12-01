# Android localization

The main Android process owns import, selection and launch preparation. Redux runs in `:engine`.
The settings shortcut does not initialize SDL or load game data. The preparation JNI library depends on
the portable localization module, not on the engine or SDL. No translation or font is embedded in the APK.

## Selection and launch

`LocalizationImport` serializes document imports and keeps progress across settings Activity recreation.
`LocalizationStore` retains validated ZIPs in private files storage, separated from disposable cache.
Import writes the draft selection only after successful validation. Enable/disable also edits that draft.
The active selection changes only when the player applies it. An unchanged effective selection does not restart.

`GameLauncher` first prepares a new writable run, then stops the previous engine, publishes the selection and
launch record, and prunes old runs. A preparation error keeps the previous selection and engine.
The record contains the selected game root, prepared directory and a one-use launch ticket.
`GameActivity` claims the ticket through the main-process provider before starting Redux. Android restoring
an already consumed Recents intent therefore requests fresh preparation rather than reusing a mutable run.
Resuming a live engine keeps its run. A new explicit launch retries a completed preparation error;
Activity recreation joins an existing transaction.

Both `--data` and `--user` receive the selected external game root. Only an enabled package adds
`--localization <private-run-directory>`. The engine loads an index, not a ZIP.
Game-version matching remains the player's responsibility. The port does not edit `SYSTEM.CFG` or CD paths.

## Resource ownership

| Content | Read order | Write destination |
| --- | --- | --- |
| SAV | user, data, existing archive lookup | user if configured, otherwise data |
| PKK / SOL / MPK | current run, user, data, existing archive lookup | current run, even when absent from the ZIP |
| Declared ordinary replacement | package mapping, then original lookup | original Redux behavior |
| Preferences / other persistent files | original Redux behavior | original Redux behavior |

Session-file tombstones suppress fallback after deletion/rename, without removing the player's base files.
Immutable extraction and writable runs are byte copies, never hardlinks. New launches restore package seeds;
SAV and preferences stay external. Cache can be rebuilt from retained ZIPs. Old run directories are not
removed until the previous engine exits. Imports interrupted by process death leave the active selection
unchanged; the next import removes unfinished ZIP copies.

The common text interface selects original glyphs or the package's declared MCZ4 bitmap capability.
UTF-8 names/callsigns are saved as held in memory; save writing does not translate or migrate fields.
Package structure and supported capabilities are specified by the standalone
[authoring Skill](../../skills/mcg-localization-pack/SKILL.md).

## Validation

Use disposable game copies and keep generated assets under ignored `.local/`. Never commit translations,
fonts, game data or saves. The portable test does not require the game:

```sh
cmake -S src/localization -B .local/localization-test
cmake --build .local/localization-test
ctest --test-dir .local/localization-test --output-on-failure
.local/localization-test/localization_test /path/to/package.zip
```

Engine tests are built by the desktop configuration of `src/android/CMakeLists.txt`. Set
`SDL_VIDEODRIVER=dummy` and `SDL_AUDIODRIVER=dummy`. `localization_game_test` accepts `--game`,
`--localization` (the test fixture ZIP), and `--work`. Run its named cases with `--only` in this order:

1. `Localization file routing and deletion` (same/different data and user roots, mutable files, tombstones, SAV).
2. `Localized logistics writes Chinese PKK and external SAV` (the supplied validation package; three font tiers and wrapping).
3. `Localized SAV survives a fresh engine run` (loads the previous case's external save in a fresh run).
4. Optional `Android-produced Chinese state loads without conversion`, with `--android-saves` pointing to
   the test device's `loc-roundtrip.sav` and `android-start1.pkk` captures.

The game-backed localization cases deliberately assert known fields from the external Chinese fixture;
they are validation fixtures, not a package requirement. `battlefield_input_test` accepts the same
optional localization/work arguments; run it both with and without localization for input regression.

For Android, use a disposable ARM64 emulator with `-no-window -no-audio -no-snapshot`, and close it afterward.
Use the actual document picker and settings UI, not injected preferences. Record screenshots, package/resource
digests, launch tickets/PIDs and file hashes for import, apply/disable, failed/interrupted import, background
resume, killed-process Recents recovery, hung-engine settings access and cache reconstruction. Check actual
deployment PKK writes and external SAV save/reload. A debug build can expose test evidence with `run-as`;
the signed release must also be installed and started independently. Desktop, emulator and physical-device
results are separate; neither automated result replaces the player's acceptance on a real phone.
