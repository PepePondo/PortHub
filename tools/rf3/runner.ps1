$ErrorActionPreference='Stop'
$env:PATH="$env:JAVA_HOME\bin;$env:ANDROID_HOME\cmake\3.22.1\bin;$env:PATH"
$ndk="$env:ANDROID_HOME\ndk\28.2.13676358"
$bt="$env:ANDROID_HOME\build-tools\36.0.0"
$j="$env:ANDROID_HOME\platforms\android-36\android.jar"
$PSNativeCommandUseErrorActionPreference=$true
New-Item -ItemType Directory -Force -Path build/classes,build/gen,build/dex,build/lib/arm64-v8a,assets/rf3 | Out-Null
& "$bt\aapt2.exe" compile --dir upstream/android/res -o build/res.zip
& "$bt\aapt2.exe" link -o build/base.apk -I $j --manifest upstream/android/AndroidManifest.xml build/res.zip --custom-package com.rama.rf3s --java build/gen
Get-ChildItem upstream/android/java,build/gen -Recurse -Filter "*.java" | ForEach-Object { '"'+$_.FullName.Replace('\','/')+'"' } | Set-Content build/sources.txt -Encoding utf8NoBOM
javac -encoding UTF-8 -nowarn -source 11 -target 11 -classpath $j -d build/classes '@build/sources.txt'
jar cf build/classes.jar -C build/classes .
java -cp "$bt/lib/d8.jar" com.android.tools.r8.D8 --release --min-api 29 --lib $j --output build/dex build/classes.jar
& "$ndk/toolchains/llvm/prebuilt/windows-x86_64/bin/llvm-strip.exe" -o build/lib/arm64-v8a/libmain.so native/libmain.so
Copy-Item build/base.apk build/unsigned.apk -Force
jar uf build/unsigned.apk -C build/dex classes.dex -C build lib/arm64-v8a/libmain.so
& "$bt\zipalign.exe" -f -p 4 build/unsigned.apk assets/rf3/runner.apk
& "$bt\aapt.exe" dump badging assets/rf3/runner.apk | Select-String '^package:|^uses-permission|^launchable-activity'
