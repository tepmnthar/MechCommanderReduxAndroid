# Mech Commander: Gold

An Android port of [MechCommander Redux](https://github.com/RevenantBob/MechCommanderRedux),
with touch gestures, configurable battlefield buttons and Android settings,
and a Windows x64 build with a portable native launcher.
Based on Redux commit `b0ada64b23fc8d1bffd6d218135c7adac124415e`.

Android **8.0+** · **ARM64** · Version defined in [`version.json`](version.json).

Game files are **not included**. Select your own complete MechCommander Gold folder
(the folder containing `MCX.EXE`) in **Port settings → Game files**.
The game reads and writes in that folder; saves follow the game's configured save path.
Long-press the application icon → **Port settings** to change the folder if the engine cannot start.

Choose English (default) or Simplified Chinese in **Port settings → Language** for the Android menus and battlefield buttons.
You can switch during a mission. Game content uses the localization package selected below.

Optional localization packages can be imported in **Port settings → Localization → Import ZIP**.
Use **Apply and restart** to enable, change or disable a package. Unsaved progress will be lost.
Packages are prepared in private app storage; game files and saves stay in the selected game folder.
No translation package is included. Package authors can use the
[localization pack Skill](skills/mcg-localization-pack/SKILL.md).

## Build

The same source tree supports both platforms:

```sh
python scripts/build.py --target windows --configuration Release
python scripts/build.py --target android --configuration Release
```

Both accept `--configuration Debug` and `--dist-dir`. The Android branch delegates to the existing
Gradle wrapper and retains its signing requirements below.

### Windows

Install Python 3.10+ and Visual Studio Build Tools with the **v145 C++ toolset** and Windows SDK.
The script builds the game, SDL and launcher from this repository. It downloads the pinned,
SHA-256-verified DirectX Shader Compiler; `--dxc-dir` can supply an existing compiler directory.
No old Localization checkout, .NET SDK, Android SDK or game data is needed to build Windows.

Extract `dist/MechCommander-Gold-win-x64-<version>-release.zip` and run **MCLauncher.exe**.
Choose a complete, writable game directory and optionally import your localization ZIP.
Later launches start the game automatically; restore the launcher from the taskbar or run it again
to change settings. `MCLauncher.exe --settings` opens settings without automatically starting a game.
Saves remain in the selected game directory; launcher settings, retained ZIPs and caches live beside
the program in `launcher-data`. No game files or localization package are included in the distribution.

See [Windows usage and save migration](src/docs/INSTALL-Windows-Launcher.txt) and
[Windows implementation, verification and Android handoff](src/docs/WINDOWS-HANDOFF.md).
Build tests with `--tests`; the handoff documents how to run them on disposable game data.

### Android

Install JDK **17 or newer** and the Android SDK command-line tools, then:

```sh
sdkmanager "platforms;android-36" "build-tools;36.0.0" "ndk;28.2.13676358" "cmake;3.22.1"
export ANDROID_HOME=/path/to/android-sdk
export JAVA_HOME=/path/to/jdk
cd src/android
./gradlew :app:assembleDebug
```

On Windows, set the same environment variables and use `gradlew.bat`.
Android Studio can also open `src/android`; `local.properties` may specify `sdk.dir`.
The Gradle Wrapper downloads Gradle **9.1.0**; Android Gradle Plugin **9.0.1** is fetched automatically.
SDL and the other native source dependencies are included. No game data or .NET SDK is needed to build.

Each build automatically exports its APK, SHA-256 checksum and JSON metadata to `dist/` at the repository root.
Names use the project, architecture, version and build type; no feature names or manual renaming.

| Build | Application ID | APK in `dist/` |
|---|---|---|
| Debug | `org.mcg.redux.test` | `MechCommander-Gold-arm64-<version>-debug.apk` |
| Release | `org.mcg.redux` | `MechCommander-Gold-arm64-<version>-release.apk` when signed |

Use `./gradlew :app:assembleRelease` for Release. Without signing configuration, its name ends in
`-release-unsigned.apk` and it cannot be installed. To sign, copy [signing.example.json](src/android/signing.example.json)
outside the repository, fill in your existing key's values, and set `MCG_SIGNING_CONFIG` to that file's path.
Alternatively, supply all four variables: `MCG_KEYSTORE` (an absolute path), `MCG_KEYSTORE_PASSWORD`,
`MCG_KEY_ALIAS`, and `MCG_KEY_PASSWORD`. Builds never generate a new release key.
Keep the key and passwords private and backed up; future updates must use the same signing identity.

Debug and Release install separately. These IDs also differ from the old v10 test package;
select the existing external game folder to reuse its saves.

## Development

`python3 scripts/android/check.py` checks the source contracts without game data.
`python3 scripts/android/verify-apk.py --distribution dist/<file>.apk` checks an exported package and its sidecars.
On macOS, with CMake, Ninja and a C++23-capable Xcode toolchain installed, run
`python3 scripts/android/test-input.py --game /path/to/complete-game` for silent, offscreen input tests.
Android device tools and the input-state notes are in `src/android` and `scripts/android`.

See [maintenance notes](MAINTENANCE.md) and the [original upstream README](UPSTREAM.md).
