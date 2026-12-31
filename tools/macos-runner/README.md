# PortHub's macOS runner

`libporthub_macos.so` runs a game's own **arm64 macOS** build on Android, with no Wine, emulator or container.
It loads the game's Mach-O executable and the dylibs it ships (FMOD, Bink), and binds their imports to
Android stand-ins:

- `src/loader.c`, `src/imports.c`, `src/dylib.c`: the Mach-O loader (segments, rebases, binds, export tries, fat
  files, initialisers) and the import table.
- `src/dsys.c`: libSystem (Darwin's libc, pthreads, dispatch, file and time calls) on bionic.
- `src/objc.c`, `src/found.c`: a small Objective-C runtime, and Foundation/AppKit stand-ins (NSString, NSArray,
  NSDictionary, NSBundle, NSWindow, NSScreen and the rest the game uses).
- `src/sdl.c`: SDL2's game controller API on Android's gamepad input.
- `src/coreaudio.c`: CoreAudio (AudioUnit output, AudioQueue) on AAudio.
- `src/mtl.cpp`: Metal on Vulkan. Shaders are translated at run time from the game's Metal libraries (AIR, which is
  LLVM bitcode) to SPIR-V by `air2spv/`, which reuses dxil-spirv's bitcode reader, SPIR-V builder and control-flow
  structurizer.
  PC textures the driver can't read go through `../hades-runner/bc_layer.c`, always as ETC2, since the game sizes its
  memory beforehand. Without `VK_KHR_push_descriptor` each draw gets a descriptor set of its own, and without
  `VK_EXT_extended_dynamic_state` the drawing state goes into the pipeline. `adb shell setprop debug.porthub.bc 0` and
  `debug.porthub.gaps 1` try that on a device that has them all.
- `src/host.c`: the NativeActivity. It reads `assets/porthub.properties` (`root`, `exe`, `home`, `log`) that
  PortHub writes into the game's app, and feeds the window, input and screen size to the game.

None of the game's code or data is part of the runner, and nothing of the game is shipped: PortHub downloads the
player's own copy from Steam and builds a small app for it on the device (`template/`, `MacBuilder.kt`).

The first game is Hades II (recipe `hades2-macos`). Other games need whatever further stand-ins their imports call
for; the import summary at the top of the log lists any that are missing.

## Building

Needs the Android NDK r27c, CMake and Ninja, a dxil-spirv checkout at commit
`7ce4a2d2aae92fd4a078c10a59178bafa0668af0` (MIT; only the spirv-headers submodule is needed) with our changes applied, and AdrenoTools
(BSD-2-Clause, with its submodule), which loads the player's graphics driver:

```sh
git clone https://github.com/HansKristian-Work/dxil-spirv && git -C dxil-spirv checkout 7ce4a2d2aae92fd4a078c10a59178bafa0668af0
git -C dxil-spirv submodule update --init third_party/spirv-headers
git -C dxil-spirv apply $PWD/air2spv/dxil-spirv.patch
git clone https://github.com/bylaws/libadrenotools && git -C libadrenotools checkout 8fae8ce254dfc1344527e05301e43f37dea2df80
git -C libadrenotools submodule update --init
NDK=<android-ndk-r27c> DXIL_SPIRV=$PWD/dxil-spirv ADRENOTOOLS=$PWD/libadrenotools ./build.sh
```

This writes `libporthub_macos.so` and the NDK's `libc++_shared.so` (the game's libc++ imports bind to it) to
`app/src/main/jniLibs/arm64-v8a`. On Windows, where Ninja can't handle long paths, set `BUILD` to a short folder
such as `BUILD=C:/mrb`.

Debug settings (an `env.txt` file of `KEY=VALUE` lines in the root folder): `H2_STACKS=<seconds>`
dumps thread stacks and object counts, `H2_NO_DYLIBS` skips the game's dylibs, `H2_PAD_LOG` logs gamepad events.
