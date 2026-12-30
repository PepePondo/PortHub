# Windows startup test on Android

This developer fixture runs an original x64 EXE and two DLLs through PortHub's Windows template and Box64. It needs no game, store account, graphics driver download or container. It does not draw a frame. The result is in the runner log.

## Build

Use a Visual Studio 2019 or newer x64 developer PowerShell with the Windows SDK installed. Run from the repository root. Set `$out` to a fresh absolute output directory outside the checkout. Set `$runner` to a freshly built ARM64 `libporthub_windows.so` from the [runner build](../README.md#building). Use the stripped library for a smaller APK.

```powershell
./tools/windows-runner/smoke/build.ps1 -Output $out
$jni = New-Item -ItemType Directory -Path "$out/jni/arm64-v8a"
Get-ChildItem app/src/main/jniLibs/arm64-v8a -File |
    Where-Object Name -ne 'libporthub_windows.so' |
    Copy-Item -Destination $jni.FullName
Copy-Item -LiteralPath $runner -Destination $jni.FullName
./gradlew.bat -I tools/windows-runner/smoke/host.gradle "-PsmokeLibs=$out/jni" "-Pporthub.deviceOnly=true" :app:assembleDebug :app:assembleDebugAndroidTest
```

The opt-in Gradle script gives the test host its own application ID and includes the instrumentation only in this build. Both APKs use the normal debug output paths. Rebuild without the script before working on the regular app.

## Run on an approved, idle test device

Select one Android 12+ ARM64 device with `ANDROID_SERIAL`. Check the three test packages and folder below are **absent** before starting. Stop if any are already present. Confirm the host APK package is `dev.porthub.winsmoke` and the instrumentation APK is `dev.porthub.winsmoke.test`. Never replace the installed PortHub.

```powershell
$root = '/sdcard/Download/PortHubWindowsSmoke'
$test = 'dev.porthub.winsmoke.test/dev.porthub.WindowsSmoke'
adb shell pm list packages dev.porthub.win
adb shell ls -ld $root
adb shell mkdir $root
adb push "$out/Game" "$root/"
adb install -t app/build/outputs/apk/debug/app-debug.apk
adb install -t app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
adb shell appops set --uid dev.porthub.winsmoke MANAGE_EXTERNAL_STORAGE allow
adb shell am instrument -w -e step build $test
adb pull "$root/fixture.apk" "$out/fixture.apk"
adb install -g "$out/fixture.apk"
adb shell am instrument -w -e step launch $test
adb shell cat "$root/Logs/game.log"
```

Check each command succeeded. Only the test host gets all-files access. The fixture requests the Windows template's legacy storage permissions. PortHub checks the fixture files, marks placement complete, builds and signs its app with DesktopBuilder, and launches it with Actions. ADB stages the files and installs the APKs. The test leaves the catalog and cloud settings alone.

The launch check waits up to 30 seconds for `smoke PASS` and `[kd] ended with 0`, with **no** `smoke FAIL`. It also requires two cleanups and two catches, one pair on the worker and one on the initial thread. Look for `smoke=launch OK`. For another run, save and move the previous log out of the way first.

| Failure code | Check |
|---|---|
| 10–12 | MSVC arguments and callback registration |
| 13–16 | Handle, ordinal, static TLS and function table lookup |
| 20–23 | Suspended worker, explicit exit, TLS isolation and detach |
| 30 | Exception raised in Core, cleaned up in Module and caught in the EXE |
| 31–35 | Queued work, one-shot timer, callback arguments and teardown |
| 40 | Normal CRT callback order |

After testing, uninstall only the three packages you installed and remove only the fixture folder you created. Uninstalling the test host removes its storage permission and private signing key. The shared folder holds the synthetic files, test APK, empty home tree and log until removed.
