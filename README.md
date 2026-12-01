# Mech Commander: Gold

An Android port of [MechCommander Redux](https://github.com/RevenantBob/MechCommanderRedux),
with touch gestures, configurable battlefield buttons and Android settings.
Based on Redux commit `b0ada64b23fc8d1bffd6d218135c7adac124415e`.

Version **1.0.0** · Android **8.0+** · **ARM64**

Game files are **not included**. Select your own complete MechCommander Gold folder
(the folder containing `MCX.EXE`) in **Port settings → Game files**.
The game reads and writes in that folder; saves follow the game's configured save path.
Long-press the application icon → **Port settings** to change the folder if the engine cannot start.

## Build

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

| Build | Application ID | Output under `src/android/app/build/outputs/apk/` |
|---|---|---|
| Debug | `org.mcg.redux.test` | `debug/app-debug.apk` |
| Release | `org.mcg.redux` | `release/app-release-unsigned.apk` without signing configuration |

Use `./gradlew :app:assembleRelease` for Release. To sign it, provide all four environment variables:
`MCG_KEYSTORE` (an absolute path), `MCG_KEYSTORE_PASSWORD`, `MCG_KEY_ALIAS`, and `MCG_KEY_PASSWORD`.
The signed output is `release/app-release.apk`. Keep keys and passwords outside the repository.

Debug and Release install separately. These IDs also differ from the old v10 test package;
select the existing external game folder to reuse its saves.

## Development

`python3 scripts/android/check.py` checks the source contracts without game data.
On macOS, with CMake, Ninja and a C++23-capable Xcode toolchain installed, run
`python3 scripts/android/test-input.py --game /path/to/complete-game` for silent, offscreen input tests.
Android device tools and the input-state notes are in `src/android` and `scripts/android`.

See [maintenance notes](MAINTENANCE.md) and the [original upstream README](UPSTREAM.md).
