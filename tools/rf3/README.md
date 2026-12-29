# Rune Factory 3 Special on the Thor

Local QA only. Leave the public recipe unavailable until the launch path and controller checks are complete. The isolated QA application ID is dev.porthub.thorqa. Only the game app installed by that build receives the read grant. It has the package name dev.porthub.rf3s.

Build the runner from [aziib's GPLv3 source](https://github.com/aziib/runefactory3special-androidport/tree/eedd86227e170b1652625f60c9590e4ecd5ea2d7) at the pinned commit. Keep the source, licence, patch and compilation instructions together. The developer needs a JDK, Android SDK 36, Build Tools 36.0.0, NDK 28.2.13676358, CMake 3.22.1, Ninja and Python 3.11 or newer. Work in a new directory alongside the PortHub checkout named port.

```powershell
git clone https://github.com/aziib/runefactory3special-androidport.git upstream
git -C upstream checkout --detach eedd86227e170b1652625f60c9590e4ecd5ea2d7
git -C upstream apply ../port/tools/rf3/runner.patch
$env:PATH="$env:ANDROID_HOME\cmake\3.22.1\bin;$env:PATH"
cmake -S upstream/android -B native -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_TOOLCHAIN_FILE=$env:ANDROID_HOME\ndk\28.2.13676358\build\cmake\android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29
cmake --build native --parallel 4
& .\port\tools\rf3\runner.ps1
python -B port/tools/rf3/index.py "E:\SteamLibrary\steamapps\common\Rune Factory 3 Special" assets/rf3/index.txt
$assets=(Resolve-Path .\assets).Path
Set-Location port
.\gradlew.bat "-Pporthub.rf3Assets=$assets" "-Pporthub.deviceOnly=true" :app:assembleDebug :app:testDebugUnitTest
```

Use Windows Steam build 20332490. The local inventory contains only paths and SHA-256 digests. The launcher checks all 4,663 required files before starting. Never commit the owned game, save data, ZIP, APKs or signing keys.

A local ZIP is granted read-only using Android's document picker grant. Extract only files whose names and digests match the signed index. Reopening an installed game uses its private files. The separate fallback for staged folders shares only the Steam app 2243710 folder and requires additional verification. Test both paths independently.
