# Maintenance

- Redux authorization is still pending. Confirm it before preparing the final licensing and publication text.
  No new project license has been assigned. Preserve existing upstream and third-party notices.
- `origin`: `https://github.com/tepmnthar/MechCommanderReduxAndroid.git`.
  `upstream`: `https://github.com/RevenantBob/MechCommanderRedux.git`.
  The Android port starts from `b0ada64`; upstream history is retained.
- `version.json` supplies the release name for Gradle, Android native code and Windows packaging.
  Increase `mcgVersionCode` in `src/android/gradle.properties` for each Android update.
- `mcgArtifactName` and `mcgAbi` in that same Gradle properties file own the artifact prefix and ABI.
  `gradle/distribution.gradle` automatically exports each APK and its checksum/metadata to `dist/`.
  Debug, signed Release and unsigned Release have distinct names. Use `-PmcgDistDir=/path/to/output`
  for isolated validation. Android Studio's internal APK paths remain managed by AGP.
- Release signing loads an explicit external `MCG_SIGNING_CONFIG` JSON or all four `MCG_KEY*` variables.
  Back up the existing keystore and password configuration privately; never replace them during a build
  or put them in Git history. Public certificates/fingerprints can be shared; private keys and passwords cannot.
- `TouchActions.def` owns Java/C++ event IDs. Gradle generates Java constants; never renumber existing events.
  Settings keys/defaults live in `PortSettings`; `PortSettingsSnapshot` is the process-boundary message.
- The game thread owns commands and native button state. Keep the behavior described in
  [BATTLEFIELD_STATE.md](src/android/BATTLEFIELD_STATE.md), including E/O and waypoint exceptions.
- Layout JSON and vector XML are source assets. Historical preview generators and screenshots are not build inputs.
- CI builds without game data. Input tests need a complete external installation. Device tests must use
  disposable copies and silent, headless emulators (`-no-window -no-audio -no-snapshot`), closed afterward.
- For each stable Android release, attach the signed APK, its `.apk.sha256` and `recompa.json` from
  the same distribution directory. Edit the root [Recompa manifest](recompa.json) and validate it
  against the [official schema](https://recompa.app/schema/recompa.json) when changing it.
  The per-build `.apk.json` is local metadata. See the [catalog guide](https://recompa.app/sdk/).
- Do not commit game files, APKs, local SDKs, emulator images, user settings or signing keys.
  `.local/` is reserved for ignored validation artifacts.
- Localization is included from Android 1.0.1 (validated as 1.1.0-preview.1).
  `--localization` accepts a prepared directory, never a ZIP. A new engine process requires a new writable run;
  Activity resume does not. Keep original ZIPs and extracted package caches separate from writable run files.
  Android keeps `--data` and `--user` pointed at the player's selected game folder.
- Windows uses the same data/user rule and ZIP protocol. `scripts/build.py --target windows`
  builds only MCRedux and MCLauncher (plus test binaries with `--tests`), never the editor.
  It generates the Windows version header without .NET. Dependencies come from this tree and the
  pinned DXC download. `--target android` delegates to Gradle without modifying its interfaces.
- `src/apps/MCLauncher` owns Windows configuration, background imports, fresh run preparation,
  engine lifetime and portable `launcher-data`. Keep active and draft selections distinct;
  prepare replacements before stopping the current game. Never prune a live engine's run.
- The Windows handoff and explicit validation limits are recorded in
  [WINDOWS-HANDOFF.md](src/docs/WINDOWS-HANDOFF.md). Windows checks are not Android acceptance.
