#!/bin/sh
# Builds the probe into the app's native libraries. Needs the NDK: ANDROID_NDK=<path>. It's an executable, named like a
# library because that's the only place Android lets an app run programs from.
set -e
cd "$(dirname "$0")"
bin=$(ls -d "$ANDROID_NDK"/toolchains/llvm/prebuilt/*/bin)
for t in arm64-v8a:aarch64 x86_64:x86_64; do
    "$bin/clang" --target="${t#*:}-linux-android26" -O2 -s -fPIE -pie -Wall -Wextra -Wl,-z,max-page-size=16384 \
        probe.c -o "../../app/src/main/jniLibs/${t%:*}/libgpuprobe.so" -lEGL -lGLESv3 -ldl
done
