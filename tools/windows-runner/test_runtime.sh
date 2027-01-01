#!/bin/sh
# Run from tools/windows-runner on Linux. No game files or emulator required.
set -eu
out=$(mktemp -d)
trap 'rm -f "$out/startup" "$out/dll" "$out/unwind" "$out/msvc" "$out/rtti" "$out/media" "$out/dxgi" "$out/worker" "$out/reservations"; rmdir "$out"' EXIT

cc -std=c11 -Wall -Wextra -Werror test_startup.c src/startup.c -o "$out/startup"
"$out/startup"

build_test() {
    name=$1
    shift
    cc -std=gnu11 -pthread -Wall -Wextra -Werror -I../unity-runner/il2cpp/src "$@" -o "$out/$name"
    "$out/$name"
}
build_test dll test_game_dll.c src/game_dll.c src/peload.c
build_test unwind test_unwind.c
build_test msvc test_msvc.c src/msvc_runtime.c
build_test rtti test_rtti.c src/msvc_rtti.c
build_test media test_media.c
build_test dxgi test_dxgi.c
build_test reservations test_reservations.c
# The shim implements Win32 signatures, including parameters it doesn't use.
build_test worker -Wno-unused-parameter test_worker.c src/threadpool.c
