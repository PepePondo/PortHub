# Windows startup test on Android

This developer fixture runs an original x64 EXE and two DLLs through PortHub's Windows template and Box64. It needs no game, store account, graphics driver download or container. It does not draw a frame. The result is in the runner log.

The probe checks memory reporting, 64 KiB reservation alignment, page commit, decommit, zeroing, release, local time and UTF-16 formatting, copying, search and argument parsing. It also exercises TLS, workers, timers and exception handling across DLLs. Look for `smoke memory OK` and `smoke wide and time OK` before the thread tests.

Checks 260–263 exercise the basic and extended process memory counters, working set and private usage peaks, invalid handles, short buffers and a sentinel after the basic structure.
Checks 270–274 reserve 512 ranges, release all but every seventeenth range, then commit, query and release each survivor.

Checks 264–269 poll an empty queue repeatedly, post a message and verify that a sent-only check and a non-removing peek leave it queued. A removing peek must retrieve it exactly once. Look for `smoke message polling OK`.

The number checks call the imported MS x64 functions for UTF-16 parsing, splitting and truncation. Checks 170–178 exercise `_wtoi64` and `_wtoi` with signed decimal prefixes, Unicode digits, invalid input, exact limits and range errors.

The file checks reopen the synthetic executable and read its header and tail with synchronous and overlapped handles. They verify a 64-bit offset beyond EOF, a short read, cursor position, event signaling and completion counts. The runner completes requests inline. Look for `smoke numbers OK`, `smoke synchronous reads OK` and `smoke overlapped reads OK`.

The C++ fixture compiles the same polymorphic type into Core.dll and the EXE. It checks typeid through different base classes, name and hash agreement, repeated lookups on workers and separate module cleanup. It also casts down, across and to an unrelated class with `dynamic_cast`, on an object of its own and one from Core.dll. Look for `smoke RTTI OK`. The runner decodes common MSVC x64 scalar, pointer, qualified and template names. Unsupported encodings retain their decorated spelling.

The math checks (128, 130–136) call functions that take or return a value in XMM0 through pointers. The list checks (140–147) use an interlocked list from three threads and read the process times. Look for `smoke math OK` and `smoke lists OK`.

The processor check (127) counts cores with `GetLogicalProcessorInformationEx` and compares them with `GetSystemInfo`. Look for `smoke processors OK`.

The import checks (204–215) exercise `memcpy` and overlapping `memmove` for lengths 0–129 at an uncommitted page boundary. They also check direct and dynamic TLS access, out-of-range slots and last error. Look for `smoke copy bounds and overlap OK` and `smoke TLS reuse OK`. The log line `Windows leaf imports active` identifies a run using the translated routines.

The slot check (137–139) frees a TLS slot that another running thread still has a value in, and takes it again. It has to read zero in both threads. Look for `smoke TLS reuse OK`.

The event checks (180–189) put two single-object waits, a multi-object wait and an alertable wait on one manual-reset event. All four workers must wake. They also check zero-timeout polling and that two signals on an already set auto-reset event cannot accumulate. Look for `smoke event waits OK`.

The write order check (148–149) runs 1,638,400 iterations with plain reads and repeats with a fence between reads. It logs both counts. Check 149 fails at 50 or more stale observations in the fenced run. The plain count is diagnostic. See [Memory order](../README.md#memory-order).

The locale probe checks UTF-16 size queries, short buffers, both UI language formats, locale identifiers and the two-letter country code. It also checks access to the CRT time-zone globals before and after `_tzset` and from worker threads. Look for `smoke locale and zone OK`. The Windows guest currently uses the runner's US English profile. The time-zone names and standard offset come from Android independently of that profile.

The Media Foundation test exercises direct MFPlat imports and delayed lookup through Windows module handles. It checks SDK version errors, nested full and lightweight starts, worker access, extra shutdowns and restarting. Look for `smoke media startup OK`. Only the platform lifetime is implemented. The test does not open or decode media.

For a Vulkan graphics check, add `-Graphics` to the `build.ps1` command below. The probe creates a DXGI factory before loading D3D11, enumerates the first adapter, reads its description and creates another factory by dynamic lookup. It requests a feature level 11.0 device on the enumerated adapter and releases the COM objects. Look for `smoke DXGI adapter OK` and `smoke D3D11 device OK`. This optional test does not create a swap chain or present a frame.

For an audio check, add `-Audio` to `build.ps1`. This can be combined with `-Graphics`. The SDK probe looks up XAudio2Create by name and by redistributable ordinal 1. It queues a short, low-level mono PCM16 signal at 24 kHz, submits the next buffer in a guest callback and checks flushing with playback stopped. A separate stereo float voice checks the 48 kHz frame count. Look for `smoke XAudio2 OK` and `[xaudio] AAudio accepted first non-silent mix`. These verify guest callbacks and Android writes. They cannot confirm speaker output.

The controller check links a generated import library for XInput 1.3. The EXE imports GetState and SetState by ordinal 2 and 3, checks that an absent slot returns the disconnected error, then checks slot zero and dynamic lookups. Look for `smoke XInput ordinals OK`. This checks the Windows interface. It does not require a connected pad or test motor output.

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

Select one Android 12+ ARM64 device with `ANDROID_SERIAL`. Check the test packages and folder below are **absent** before starting. Stop if any are already present. Confirm the host APK package is `dev.porthub.winsmoke` and the instrumentation APK is `dev.porthub.winsmoke.test`. Never replace the installed PortHub.

### Runner only, using private storage

For a repeatable runtime test without all-files access, add `"-PsmokeGame=$out/Game"` to the Gradle command. Use only the generated fixture directory. This includes the synthetic files in the instrumentation APK and registers a non-exported GameActivity in a separate process of the debug host. The test uses the host's target SDK and runs on Android's primary user. It does not test APK generation, installation of a separate game app or shared-storage access.

```powershell
adb shell pm list packages dev.porthub.win
adb install -t app/build/outputs/apk/debug/app-debug.apk
adb install -t app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk
adb shell am instrument -w -e step private dev.porthub.winsmoke.test/dev.porthub.WindowsSmoke
adb shell run-as dev.porthub.winsmoke cat files/fixture/Logs/game.log
```

Look for `smoke=private OK`. Uninstall both test packages after testing. This also removes their private files.

### Full packaging and launch through PortHub

Use the original Gradle command without `smokeGame`. The Windows template targets API 28 for legacy file access. Android may show a Play Protect warning during installation. Keep device protections enabled and leave install decisions to the device owner.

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

Look for `smoke=launch OK`. For another run, save and move the previous log out of the way first. After testing, uninstall only the three packages you installed and remove only the fixture folder you created. Uninstalling the test host removes its storage permission and private signing key. The shared folder holds the synthetic files, test APK, empty home tree and log until removed.

## Results

Both launch checks wait up to 30 seconds for `smoke PASS` and `[kd] ended with 0`, with **no** `smoke FAIL`. They require two cleanups and two catches, one pair on the worker and one on the initial thread.

| Failure code | Check |
|---|---|
| 10–12 | MSVC arguments and callback registration |
| 13–16 | Handle, ordinal, static TLS and function table lookup |
| 20–23 | Suspended worker, explicit exit, TLS isolation and detach |
| 30 | Exception raised in Core, cleaned up in Module and caught in the EXE |
| 31–35 | Queued work, one-shot timer, callback arguments and teardown |
| 40 | Normal CRT callback order |
