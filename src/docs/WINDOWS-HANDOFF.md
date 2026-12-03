# Windows packaging and Android handoff

## Scope

This repository now builds the Windows x64 game and native launcher as well as retaining the
Android project. Windows is the only platform built and tested for this integration. No APK,
Android build, device test or CI run was initiated. The user reported that the delivered Windows
package worked in their testing on 2026-12-03.

## Build and distribution

```powershell
python scripts/build.py --target windows --configuration Release --tests
python scripts/build.py --target windows --configuration Debug
python scripts/windows/verify-package.py dist/MechCommander-Gold-win-x64-1.0.1-release.zip
```

Requirements: Windows, Python 3.10+, Visual Studio v145 C++ Build Tools and Windows SDK.
The build uses this repository's sources and dependencies, with the pinned DXC compiler
download checked by SHA-256. `--dxc-dir` accepts an existing compiler directory.
`version.json` provides the version; the script generates the native version header without
requiring .NET. Git revision and dirty status are recorded; source snapshots without `.git`
use `source-archive` as their revision.

The ZIP contains MCLauncher.exe, MCRedux.exe, SDL3.dll, usage instructions, notices and a file
hash manifest. Separate JSON and SHA-256 sidecars describe the distribution. It contains no
editor, game resources, localization ZIP, settings or caches. `dist` and `.local` stay untracked.
No dependency on the old Localization project is needed to compile or package.

The unified Android command is only a dispatcher to the existing Gradle wrapper:

```powershell
python scripts/build.py --target android --configuration Release
```

Its execution and signing behavior must be verified by the Android owner. Both targets accept
`--dist-dir`; the Android dispatcher forwards this as `mcgDistDir`.

## Launcher and runtime contract

- MCLauncher.exe is the user entry point. First use opens settings; later launches use the last
  active configuration automatically. `--settings` suppresses automatic launch. A second instance
  restores the existing launcher's window. While a game runs, closing the window minimizes it.
- Selection edits are a draft until applied. ZIP import copies the archive internally, validates
  it and retains it by digest before saving the draft. Failed import leaves the previous selection.
  Background import and preparation report status and errors in the window.
- `launcher-data/settings.json`, `packages/<digest>.zip`, `cache/packages` and `cache/runs`
  remain beside the program. Keep the entire directory together when moving the application.
  The external game path must be selected again if the game itself moves. An unwritable program
  or game directory produces an error; there is no silent fallback to a profile directory.
- Each localized launch calls `Package::Import` and `PrepareRun` before starting the engine.
  Retained ZIPs rebuild missing or damaged package caches. The engine receives
  `--localization <prepared-directory>` and calls `ActivatePrepared`; it never receives a ZIP.
- `--data <game-directory>` and `--user <game-directory>` intentionally point to the same folder.
  SAV and persistent preferences remain there. Localized PKK/SOL/MPK writes use the new run,
  including files not originally supplied by the package. Disabling localization restores normal
  game file handling. The old PC separate user directory is not copied automatically; see
  [save migration instructions](INSTALL-Windows-Launcher.txt).
- Applying changes to a running game asks about lost unsaved progress. Preparation finishes
  before the current process is stopped. A preparation failure leaves that game running.
- A process lease checks PID, creation time and executable identity. An inherited file lock
  protects a live engine's run even if the launcher exits unexpectedly. A later launcher can
  reattach; cleanup preserves live runs and skips junctions. Native Unicode APIs, UTF-8 JSON
  and extended Windows paths support non-ASCII paths and long cache paths.

## Changed shared files and compatibility

| Area | Change / Android impact |
| --- | --- |
| `src/localization/src/Localization.cpp` | Convert UTF-8 resource paths through `make_preferred()`. Required for Windows extended paths containing ZIP-style `/` separators. POSIX separators are unchanged. This is the only shared runtime implementation change. |
| `src/localization/Localization.vcxproj` | New Windows static library using the existing miniz, JSON and PicoSHA2 sources. No CMake or Gradle interface change. |
| `src/MechCommander.props`, `src/lib/MCCore/MCCore.vcxproj` | Add localization include/link dependency and compile the existing MCBitmapFont implementation for Windows. |
| `src/MCRedux.slnx`, `src/apps/MCLauncher/*` | Windows-only launcher and backend test targets. |
| `src/apps/MCRedux/mc_tests.vcxproj` | Compile existing `src/android/test/LocalizationGameTest.cpp` cases into the Windows test executable. No changes to that shared test source. |
| `scripts/build.py`, `scripts/windows/verify-package.py` | Unified build dispatcher and Windows package verification. |

`mcg-localization` protocol v1, manifest structure, numbered strings, translated packet images
and MCZ4 fonts retain the existing format. Package import, preparation and activation APIs are
unchanged. Android settings, touch controls, lifecycle code and Gradle build files are unchanged.

## Windows verification

Completed checks:

- Release build with test executables; Debug build from an isolated source snapshot without `.git`
  or pre-existing build products. Both distributions passed exact file-list, manifest and SHA-256 checks.
- Standalone localization tests: protocol validation, numbered strings and missing-string fallback,
  translated packet indexing, invalid hashes/paths/fonts, cache rebuilding and fresh run isolation.
  The current external package imported without conversion: `mcg-darkest-hours.zh-CN`, SHA-256
  `dde06050f72176c8f4251a87110eb0c2925aa6627bd2481af69d5c229618159f`.
- Launcher backend tests: settings persistence, removed source ZIP, invalid and interrupted import,
  missing/corrupt caches, Unicode and long paths, command-line quoting, duplicate engine rejection,
  failed preparation preserving the game, reattachment, restart, safe cleanup and directory relocation.
- Windows engine cases: `Localization file routing and deletion` (129 checks),
  `Localized logistics writes Chinese PKK and external SAV` (40 checks), and
  `Localized SAV survives a fresh engine run` (13 checks). These cover the three MCZ4 sizes,
  width/wrapping, Chinese pilot data, deployment writes and fresh-process save loading.
- Actual extracted-package UI: first setup, native game-folder selection, ZIP import, Chinese
  main menu and campaign deployment screen, localization disable with restart confirmation,
  English original menu, game exit and return to launcher settings.

Reproduce the backend and engine checks with external fixtures; the game directory **must be
a disposable complete copy**, because the tests write saves and settings. Run the three engine
cases in order with the same game and work paths:

```powershell
$zip = 'D:\fixtures\localization.zip'
$game = 'D:\fixtures\disposable-game'
$work = 'D:\fixtures\windows-tests'
& src/build/bin/x64/Release/launcher_tests.exe $zip $work
$cases = @(
  'Localization file routing and deletion'
  'Localized logistics writes Chinese PKK and external SAV'
  'Localized SAV survives a fresh engine run'
)
foreach ($case in $cases) {
  & src/build/bin/x64/Release/mc_tests.exe --only $case --game $game --localization $zip --work $work
  if ($LASTEXITCODE -ne 0) { throw "Failed: $case" }
}
```

The backend tests simulate interrupted imports and launcher loss; they are not exhaustive
power-failure testing. Chinese/long-path coverage includes storage and child-process arguments,
not a separately created Chinese Windows user account. Automatic-start UI reinspection was
interrupted when the user stopped computer use; no additional automated claim is made for that
inspection. The user subsequently reported that the delivered package worked. Complete campaigns,
extended gameplay and every Windows display/driver configuration were not part of automated acceptance.

## Android owner checklist (not run here)

1. Build using the new Android dispatcher and the existing Gradle path; verify signing and distribution sidecars.
2. Verify shared `make_preferred()` conversion on Android with the same ZIP; import, cache recovery,
   numbered text, translated art, all three font sizes, wrapping and fallback.
3. Verify settings changes, apply/restart, background/resume, process recreation and run cleanup.
4. Confirm external SAV/preferences and per-run PKK/SOL/MPK routing, then save and reload Chinese data.
5. Verify installation, touch gestures, battlefield buttons and physical-device gameplay.
6. If validating cross-platform saves, supply Android-produced fixtures explicitly; the
   `Android-produced Chinese state loads without conversion` case was not run on this side.
