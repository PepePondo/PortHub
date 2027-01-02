#!/bin/sh
# Builds libporthub_windows.so, the Windows runner, into app/src/main/jniLibs. Needs Box64 v0.4.4 built for Android
# (see ../unity-runner/il2cpp/build.sh), CMake and Ninja.
#   ANDROID_NDK=<ndk> BOX64=<box64 source tree> ADRENOTOOLS=<checkout> ./build.sh
set -e
cd "$(dirname "$0")"
: "${ANDROID_NDK:?set ANDROID_NDK}"; : "${BOX64:?set BOX64}"
: "${ADRENOTOOLS:?set ADRENOTOOLS to the checkout used for tools/gpu-probe}"
cmake -S . -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-31 -DCMAKE_BUILD_TYPE=RelWithDebInfo -DBOX64="$BOX64" \
    -DANDROID_STL=c++_static -DADRENOTOOLS="$ADRENOTOOLS" -DWINDOWS_PROFILE_JIT="${WINDOWS_PROFILE_JIT:-OFF}"
cmake --build build
BIN=$(ls -d "$ANDROID_NDK"/toolchains/llvm/prebuilt/*/bin | head -1)
"$BIN/llvm-strip" build/libporthub_windows.so -o ../../app/src/main/jniLibs/arm64-v8a/libporthub_windows.so
