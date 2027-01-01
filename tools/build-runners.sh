#!/usr/bin/env bash
# Run in a clean Linux checkout. The runner scripts replace files under app/src/main.
# bash tools/build-runners.sh bridge|macos|box64 /absolute/path/to/new-output
set -euo pipefail
cd "$(dirname "$0")/.."
target=${1:?choose bridge, macos or box64}
out=${2:?give a new output directory}
[[ "$out" == /* ]] || { echo 'Use an absolute output path' >&2; exit 1; }
mkdir "$out"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export NDK="${ANDROID_HOME:?set ANDROID_HOME}/ndk/27.2.12479018"
export ANDROID_NDK="$NDK" ANDROID_NDK_HOME="$NDK"
export CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-3}
export CMAKE_POLICY_VERSION_MINIMUM=3.5
bin="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
libs=app/src/main/jniLibs
arm=$libs/arm64-v8a
pad=app/src/main/assets/unity/pad
git rev-parse HEAD > "$out/SOURCE"
cat "$NDK/source.properties" >> "$out/SOURCE"

checkout() {
    git init -q "$3"
    git -C "$3" fetch -q --depth=1 "https://github.com/$1.git" "$2"
    git -C "$3" checkout -q --detach "$2"
    echo "$1 $2" >> "$out/SOURCE"
}

# Copy only files the build just produced. Check the architecture before publishing.
collect() {
    local arch=$1
    shift
    for file in "$@"; do
        "$bin/llvm-readelf" -h "$file" | grep -E "Machine: +($arch)$"
        cp --parents "$file" "$out"
    done
}

export ADRENOTOOLS="$work/adrenotools"
checkout bylaws/libadrenotools 8fae8ce254dfc1344527e05301e43f37dea2df80 "$ADRENOTOOLS"
git -C "$ADRENOTOOLS" submodule update --init --recursive

case "$target" in
    bridge)
        rm -f "$arm"/{libgpuprobe,libhook_impl,libmain_hook}.so "$libs/x86_64/libgpuprobe.so" "$pad"/{arm64-v8a,armeabi-v7a}/libporthub_pad.so
        sh tools/gpu-probe/build.sh
        sh tools/bridge/pad/build.sh
        collect AArch64 "$arm"/{libgpuprobe,libhook_impl,libmain_hook}.so "$pad/arm64-v8a/libporthub_pad.so"
        collect ARM "$pad/armeabi-v7a/libporthub_pad.so"
        collect 'Advanced Micro Devices X86-64|AMD x86-64' "$libs/x86_64/libgpuprobe.so"
        # Rebuild the Java side of the bridge as well. Keep template APKs out of the app source tree.
        echo '81a82aaea5abcc8ff68b3dfcb58b3c3c429378efd98e7433460610fecd7ae45f  gradle/wrapper/gradle-wrapper.jar' | sha256sum --check
        sh gradlew :unity-template:assembleRelease :macos-template:assembleRelease :windows-template:assembleRelease :godot-template:assembleRelease --console=plain
        for game in unity macos windows godot; do
            apks=(tools/"$game"-runner/template/build/outputs/apk/release/*.apk)
            if [[ $game == godot ]]; then apks=(tools/godot-runner/template/build/outputs/apk/*/release/*.apk); fi
            for apk in "${apks[@]}"; do
                unzip -tq "$apk"
                cp --parents "$apk" "$out"
            done
        done
        ;;
    macos)
        export DXIL_SPIRV="$work/dxil-spirv"
        checkout HansKristian-Work/dxil-spirv 7ce4a2d2aae92fd4a078c10a59178bafa0668af0 "$DXIL_SPIRV"
        git -C "$DXIL_SPIRV" submodule update --init third_party/spirv-headers
        git -C "$DXIL_SPIRV" apply "$PWD/tools/macos-runner/air2spv/dxil-spirv.patch"
        rm -f "$arm"/{libporthub_macos,libc++_shared}.so
        BUILD="$work/macos" sh tools/macos-runner/build.sh
        collect AArch64 "$arm"/{libporthub_macos,libc++_shared}.so
        ;;
    box64)
        cc -std=c11 -Wall -Wextra -Werror tools/windows-runner/test_pointer.c -o "$work/test_pointer"
        "$work/test_pointer"
        export BOX64="$work/box64"
        checkout ptitSeb/box64 2f130fab1d6e1a4ee8a71dc60cfdfcc839ad192a "$BOX64"  # v0.4.4
        android=(-G Ninja -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake"
            -DCMAKE_BUILD_TYPE=RelWithDebInfo -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-30)
        cmake -S "$BOX64" -B "$BOX64/build-a64" "${android[@]}" -DANDROID=1 -DARM_DYNAREC=ON
        cmake --build "$BOX64/build-a64" --target mainobj interpreter dynarec
        rm -f "$arm/libporthub_windows.so"
        sh tools/windows-runner/build.sh
        collect AArch64 "$arm/libporthub_windows.so"
        cmake -S tools/hades-runner -B "$work/hades" "${android[@]}" -DBOX64="$BOX64" -DADRENOTOOLS="$ADRENOTOOLS" -DANDROID_STL=c++_static
        cmake --build "$work/hades" --target hadesprobe guest-stub
        python3 tools/hades-runner/package_probe.py "$work/hades" --ndk 27.2.12479018 --assets "$out/assets"
        unzip -tq "$out/assets/hades/runner.apk"
        unzip -p "$out/assets/hades/runner.apk" lib/arm64-v8a/libhadesprobe.so > "$work/runner.so"
        "$bin/llvm-readelf" -h "$work/runner.so" | grep -E 'Machine: +AArch64$'
        ;;
    *) echo "Unknown target $target" >&2; exit 1 ;;
esac

cd "$out"
find . -type f ! -name SHA256SUMS -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS
