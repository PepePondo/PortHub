# KenshiDroid on the download volume

This debug integration lets PortHub install a matching ARM64 runner, place a player's Steam copy beside the download and launch the managed instance. It skips the ZIP importer. Stock KenshiDroid has no such handoff. A normal build keeps this experimental entry unavailable.

## Build for a device test

Use Python 3.10+, Git, JDK 17 or newer, Android SDK 36 and the same local debug signing key for both projects. Run the following from the PortHub checkout with an empty work directory outside it.

```sh
python tools/kenshi-runner/prepare.py ../kenshi-build
./gradlew "-Pporthub.kenshiAssets=$PWD/../kenshi-build/assets" -Pporthub.deviceOnly=true :app:assembleDebug
```

On Windows use the absolute assets directory printed by the script and `gradlew.bat`. Use a dedicated QA application ID when an existing installation of PortHub must stay intact. The runner uses `com.kenshidroid.porthub` and can coexist with `com.kenshidroid`. The debug assets directory may contain only `kenshi/runner.apk`. Release builds ignore it.

The preparation script checks out [KenshiDroid 0.1.5](https://github.com/udarmolota/KenshiDroid/tree/8812d9ac9b464a47507c632fe2b85291de58e86c), applies the launcher changes and updates an upstream test for the current graphics argument list. It checks the SHA-256 of the [upstream v4 APK](https://github.com/udarmolota/KenshiDroid/releases/tag/0.1.5) before extracting the matching JNI libraries, MeitouClient and startup hooks. Gradle obtains the pinned .NET runtime and zstd separately. Pass `--apk <file>` for a cached upstream release or `--gradle <file>` for an existing Gradle 8.13 installation. No PC game files are used in this build.

## Device checks

1. Use a player-owned Steam Windows installation. The expected build is Kenshi 1.0.68. Allow space for both the source and about 12.2 GB of placed files on the selected volume. PortHub uses its normal shared storage permission and Android install confirmation.
2. Run setup. The recipe requires `resources.cfg`, `kenshi_x64.exe` and `data/gamedata.base`. MeitouClient reads the sound codebooks from the executable. The runner reads data and locale files directly in `Android/media/com.kenshidroid.porthub/Kenshi`. It stores Meitou saves and settings in its private instance. Uninstalling the test runner can remove both.
3. Check the managed instance only appears after PortHub writes `.porthub-ready` at the end of placement. An interrupted copy or two complete copies on different volumes should leave the instance unavailable. The launcher accepts the fixed name `PortHub` and never accepts a path from another app.
4. Launch from PortHub and record any driver warning, menu rendering, controller response and save reload separately. Reopen the game with the card absent to check that the private save is retained.

The optional instrumentation check uses PortHub's own package and signing checks. With the Android test helpers compiling (see [#119](https://github.com/PepePondo/PortHub/pull/119)), build and install the matching debug Android test APK. Run `adb shell am instrument -w -e kenshi inspect <QA-ID>.test/dev.porthub.BridgeCheck`. Replace `inspect` with `launch` to call PortHub's launch action. A true launch result means Android accepted the intent. It does not confirm gameplay.

## Distribution

Keep the generated checkout, assets, debug keys and APKs outside this repository. The launcher patch modifies upstream GPLv3 source. See [upstream licenses](https://github.com/udarmolota/KenshiDroid/tree/0.1.5/LICENSES) for the components. A public release needs a maintained signing and source distribution plan and review of the included engine and library licenses. No public runner is published by this change.
