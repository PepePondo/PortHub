# PortHub's Windows runner

`libporthub_windows.so` runs a **64-bit GameMaker game that draws with Direct3D 11** from its own Windows files, with no Wine or container. Games: HoloCure (recipe `holocure-windows`) and OTXO (`otxo-windows`).

- [Box64](https://github.com/ptitSeb/box64) 0.4.4 runs the game's x64 code.
- [DXVK](https://github.com/doitsujin/dxvk) 1.10.3 turns Direct3D 11 into Vulkan. PortHub ships its original x64 `d3d11.dll` and `dxgi.dll`. This is the last version that works with Vulkan 1.1, which many phones' own drivers have.
- Everything else the game asks Windows for is our own code in `src/`, on top of Android's window, sound (AAudio), controller and Vulkan driver.

**Credit:** the Direct3D 11 part, the sound and most of the Windows functions come from the Keep Driving runner by [santigt11](https://github.com/santigt11) in [PepePondo/PortHub#30](https://github.com/PepePondo/PortHub/pull/30), GPL-3.0. The rest is shared with `../hades-runner` and `../unity-runner/il2cpp`.

No game files are part of the runner. PortHub downloads the player's own copy from Steam and builds a small app for it on the device (`template/`, `DesktopBuilder.kt`).

## What a game sees

| Windows | On the device |
| --- | --- |
| `C:\Game` | The game's files (`root` in the recipe) |
| `C:\Users\Player` | The player's folder (`home` in the recipe); saves usually go to `AppData\Local\<game>` in it |
| Anything else on `C:` | Also the player's folder |

The game must not sit at the root of a drive: GameMaker cuts "working directory plus one backslash" from its paths, and at `C:\` that also cuts the first letter.

Steam's functions are left out, so a game sees what it would when Steam isn't running. The runner never claims that a game or an extra is owned.

## Needs

Android 12 (for a picture that survives leaving the game) and Vulkan 1.1. PortHub checks both before Set up.

## Building

Build Box64 0.4.4 for Android first, as in `../unity-runner/il2cpp/build.sh`. Then, with CMake and Ninja:

```sh
ANDROID_NDK=<android-ndk-r27c> BOX64=<box64 source tree> sh build.sh
```

This writes the library into `app/src/main/jniLibs`. The two DXVK files are in `app/src/main/assets/windows` and come unchanged from DXVK's 1.10.3 release.

## Adding a game

1. Check that the program is x64 and imports `d3d11.dll`. A 32-bit game won't run.
2. Copy the `holocure-windows` recipe and change the folders and the program's name.
3. Start the game and read its log. `[pe] missing` lists Windows functions the runner doesn't have; most are never called. The last lines before a crash usually name the one that matters.
4. Check where the saves land, that leaving and returning keeps the picture, and the speed in a busy level. Speed depends on the processor: one thread of the game does most of the work.
