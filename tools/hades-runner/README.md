# Hades I on Android

This directory contains the Steam file selection and a native Vulkan window adapter. It does **not** boot Hades yet. Keep the recipe outside the Android catalog until Set up can download, prepare and launch the game without a second launcher or a manual import.

## File selection

Steam app 1145360 splits [content](https://steamdb.info/depot/1145361/) and [release binaries](https://steamdb.info/depot/1145363/). Keep the relative paths of Content and x64Vk. The Vulkan executable loads EngineWin64sv.dll, which exports AppMain and InitWindow. The selected files include the Vulkan shaders and omit the debug depot, DirectX executables and symbol files. No game assets belong in Git.

Run the app unit tests with PORTHUB_HADES_DIR pointing to the root of a local Steam install for an optional read-only check. The synthetic selection test runs without the game.

## Native bridge

Build with an Android NDK toolchain from this directory.

```sh
cmake -S . -B build/android -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26
cmake --build build/android
```

The static library expects the existing Box64 bx_import_bridge implementation at final link. The host must call hades_set_window on window creation and clear it before releasing the window. After Box64 initialization, consult hades_wsi_proc from the guest Vulkan loader for global and enabled instance commands. The adapter maps the extension name in both directions and creates a real Android surface. [Android WSI](https://docs.vulkan.org/spec/latest/chapters/VK_KHR_surface/wsi.html) guarantees queue family presentation support. Surface creation takes a temporary window reference to cover concurrent teardown.

The adapter uses driver allocation and rejects unsupported instance and surface extension chains. Keep guest callbacks out of native driver calls. Unsupported commands return NULL from the lookup. The rest of Vulkan still needs ABI-aware dispatch, including floating-point arguments and matching allocation policy on creation and destruction.

Run the mock driver tests on a host with Vulkan headers. No GPU or Vulkan runtime is required.

```sh
cmake -S . -B build/host -DVULKAN_HEADERS=/path/to/include
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

## Remaining integration

1. Extend the PE host for the executable and engine DLL, including per-module imports, TLS and startup. Trace the first missing calls with an owned copy.
2. Connect Vulkan dispatch and the Android window lifecycle. Verify shader support, texture formats and swapchain recreation on device. Bring up audio, controller input and persistent saves.
3. Reuse the Hades II on-device app packaging flow with a separate game and save directory. Test fresh setup, launch, gameplay, suspend, resume and save reload before enabling the recipe.
