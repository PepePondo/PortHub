#!/bin/sh
# From a clean checkout with ANDROID_NDK_HOME, curl, unzip and sha256sum.
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
archive=sqlite-amalgamation-3550000
curl -fsSL --proto '=https' "https://sqlite.org/2026/$archive.zip" -o "$tmp/src.zip"
echo "c3408626159420e3096ff78825648787eb92e3e1250ecbae1ea096cfeb1fd782  $tmp/src.zip" | sha256sum -c -
unzip -q "$tmp/src.zip" "$archive/sqlite3.c" -d "$tmp"
bin=$(ls -d "$ANDROID_NDK_HOME"/toolchains/llvm/prebuilt/*/bin | head -1)
for t in armeabi-v7a:armv7a-linux-androideabi26 arm64-v8a:aarch64-linux-android26; do
    out=../../../app/src/main/assets/unity/plugins/${t%%:*}
    mkdir -p "$out"
    build() {
        name=$1
        shift
        "$bin/clang" --target="${t#*:}" -shared -fPIC -Oz -Wl,-z,max-page-size=16384 -Wl,--build-id=none \
            -Wl,-soname,"$name" -s -o "$out/$name" "$@"
    }
    build libsqlite3.so -DSQLITE_THREADSAFE=1 -DSQLITE_OMIT_LOAD_EXTENSION -DSQLITE_TEMP_STORE=3 "$tmp/$archive/sqlite3.c" -lm
    build libXInputInterface.so -Wall -Wextra xinput.c
done
