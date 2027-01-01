# FINAL FANTASY X HD for Android

Experimental, Steam app 359870, FFX only. This is an optional build input for maintainers.
Players press Set up in PortHub, confirm Android's installer and wait for local ARM64 conversion.
The game requires Android 12+, Vulkan 1.3 with dynamic rendering and online Steam verification.
Keep the approximately 20 GiB download and allow another 3 GiB internally for setup.
The game reads the archive in place. Keep the SD card mounted.

## Source and trust

[RetroWave64 v0.2.0](https://github.com/RetroWave64/Final-Fantasy-X-X-2-HD-Remaster-Recomp/tree/f9ca36fe8fe712416022562893848806cefb19b6)
is the MIT source base. Review the pinned source alongside `runner.patch` (edits) and `overlay/`
(additions and replacements). The upstream updater, second login and simulated Steam session are
removed. Steamworks reports unavailable. PortHub checks ownership online before every launch.
The runner requires a positive answer for this app ID, the correct calling package, a matching
PendingIntent creator, the pinned host certificate and one read-only content grant.
There is no standalone launch or network permission in the game app.

Only the public PortHub certificate digest is used at build time. The unconfigured build omits the
template. The production installer is visible only to a correctly signed host. Android protects
both the launch activity and the bridge with the runner's signature/known-signer permission.
PortHub signs the final game APK locally with its existing game key, verifies the installed
signer before sharing files and reuses that key for updates. Keep the same launcher installation.
The QA and production runners have different package names.

## Prepare the build

Use Windows x64, PowerShell, Git for Windows with Bash, bsdtar (tar.exe), Python 3.12+ with
capstone 5.0.7 and pefile 2024.8.26, JDK 21, SDK platform 36, Build Tools 35.0.0, SDK CMake
with Ninja and NDK 28.2.13676358. Set JAVA_HOME and ANDROID_HOME. Use short absolute paths
outside the PortHub checkout for build outputs. Begin at the PortHub root.

Prepare clean checkouts with Git line-ending conversion disabled. Set the variables below to
their absolute paths. Use the exact revisions.

| Location | Upstream | Revision |
| --- | --- | --- |
| `$env:PCRECOMP` | [pcrecomp](https://github.com/sp00nznet/pcrecomp) | a5266e350d0ce88b7101ae4c20d08aa5fcfe9a6c |
| `$env:SDL2_SRC` | [SDL](https://github.com/libsdl-org/SDL) | 5d249570393f7a37e037abf22cd6012a4cc56a71 |
| `$env:DEV_TOOLS/stb` | [stb](https://github.com/nothings/stb) | 21866938dc8288aec83f31bb02e655a0d3847cd7 |
| `$env:ADRENOTOOLS` | [libadrenotools](https://github.com/bylaws/libadrenotools) with recursive submodules | 8fae8ce254dfc1344527e05301e43f37dea2df80 |

The driver build also checks the linkernsbypass revision. The preparation script checks out libvpx.
Collect the exact AArch64 archives listed in [termux.json](termux.json) in a flat directory
using the basename of each Filename from the [Termux main repository](https://packages.termux.dev/apt/termux-main/)
or a verified archive. Check repository signatures and keep the matching sources for distribution.
The unpacker checks size and SHA-256 before extraction. Stop if a pinned version is unavailable.

```powershell
$hub = (Get-Location).Path
$work = 'E:/ffx-build'
$src = "$work/source"
$bundle = "$work/release"
$env:TERMUX = "$work/termux"
$env:NDK = "$env:ANDROID_HOME/ndk/28.2.13676358"
python -B tools/ffx-runner/prepare.py $src
python -B tools/ffx-runner/unpack.py "$work/debs" $env:TERMUX
Push-Location $src
python -B tools/release.py tables
$ndk = $env:NDK
$env:NDK = & bash -c 'cygpath -u "$NDK"'
& bash tools/build_vpx.sh
$env:NDK = $ndk
python -B tools/pack_ondevice.py
Pop-Location
./gradlew.bat -p "$src/android" "-PporthubBridge=$hub/tools/bridge" :app:assembleRelease :app:lintRelease
python -B tools/ffx-runner/stage.py $src $bundle
```

Use Git Bash for both Bash commands. Check every exit code. The input and extraction directories
for the generated trees must be new. For an offline checkout, pass local Git repositories to
`prepare.py --upstream` and `--vpx`. Do not supply an external port APK, game files or a signing key.
Review the scan count from apk_check.py. With an installed Steam copy it also samples the local
executables for comparison. Zero samples means that comparison did not run.

## Host tests

Run against the prepared source after generating the release tables. These use temporary
fixtures for ownership, file selection, cancellation, retry, slot conflicts and INI changes.

```powershell
$game = "$src/android/app/src/main/java/com/ffxthor/game"
$out = "$src/build/host-tests"
$fixtures = Get-ChildItem "$src/tools/porthub/*.java" | ForEach-Object FullName
& "$env:JAVA_HOME/bin/javac" -d $out "$game/BigFile.java" "$game/GameFiles.java" "$game/LaunchCheck.java" "$game/SlotMerge.java" "$game/GraphicsIni.java" $fixtures
if ($LASTEXITCODE) { throw "Runner checks did not compile" }
foreach ($test in 'LaunchCheckTest', 'ImportTest', 'SlotCheck') {
    $inputs = @(if ($test -eq 'ImportTest') { "$src/build/tables/assets/releases.txt" })
    & "$env:JAVA_HOME/bin/java" -ea -cp $out "com.ffxthor.game.$test" @inputs
    if ($LASTEXITCODE) { throw "$test failed" }
}
```

## Release checks

Add `"-Pporthub.ffxAssets=$bundle"` to the normal arm64 release command alongside the existing
Hades and reports settings. Distribute only the complete PortHub APK through the normal
maintainer signing process. Never publish the staged template separately. Run both checks
on the final signed APK and follow the [runner release checklist](../../docs/runner-report.md).

```powershell
python -B tools/ffx-runner/stage.py $src $bundle --check-host $signedApk
python -B tools/check_release.py $signedApk
```

The first verifies the template manifest, contents and exact copy in the host. The second
checks the actual launcher signature and release requirements. A Gradle release build made
with the default debug signer cannot exercise the production installer. Before shipping,
test a fresh Steam setup with the signed host, review the included compiler binaries,
provide the corresponding sources and notices, and verify the optional driver separately.
The release template includes LICENSE.RetroWave64, LICENSE.PortHub and licenses.txt in assets.
No driver or game payload is in the template. Driver changes require rebuilding the game.

## Isolated QA

For a debug runner use `:app:assembleDebug` with the bridge argument and
`-PporthubQaCert=<public QA launcher certificate SHA-256 in hex>`. Stage to a different
directory with `--qa-cert <same digest>`. Build the launcher with `:app:assembleDebug`,
`-Pporthub.thorQa=true` and `-Pporthub.ffxQaAssets=<QA directory>`. This uses
`dev.porthub.rp5qa` and `dev.porthub.ffxrunner`. Update the game through PortHub's
Build and install action. Preserve the existing launcher, card data and saves.
Keep Steam Cloud uploads off. Only fixed-size numbered FFX slots are shared in
`PortHub/Final Fantasy X/Saves`. Verify their hashes before and after an update.
