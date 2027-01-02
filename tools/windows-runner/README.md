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

The runner leaves Steamworks functions unresolved. Some games continue offline. Others stop
before they can check whether Steam is running. The runner never claims that a game or an extra is owned.

### Diagnosing Steam startup

PortHub can download a game through Steam without providing a running Steam client to its Windows
process. Check the sequence in `game.log` before deciding what a title needs.

| Observation | What it establishes |
| --- | --- |
| `LoadLibraryA(steam_api64.dll)` returns a handle | The runner recognized a module name. A handle alone does not prove that Valve's code ran. |
| `GetProcAddress(SteamInternal_SteamAPI_Init) -> NULL` | The caller could not find the function. This lookup tells us nothing about the player's license or whether the game permits offline play. |
| The original Steamworks DLL reports a client error in a diagnostic build | Initialization reached Valve's code. Check whether the game exits, requests a Steam launch or continues to another subsystem. |

For a controlled test, verify the original library's publisher and compare the file hashes before
and after transfer. Keep it in the player's game folder, outside the APK. Record the last successful
step and the first failing call after it. A later delay-load failure can produce the same exception
code as a missing Steam function. Reaching another subsystem does not establish that gameplay works.

Preserve the game's launch arguments, restart requests and store checks. A successful download cannot
stand in for [Steamworks initialization](https://partner.steamgames.com/doc/api/steam_api#SteamAPI_Init).
If the game requires an unavailable client service, leave the title unsupported.

## Needs

Android 12 (for a picture that survives leaving the game) and Vulkan 1.1. PortHub checks both before Set up.

## Graphics drivers

Android's own driver is the default. Set up the game again in place to update an older game app.
The Graphics tab can use a driver the player added and PortHub tested on this device, including
Android builds of PanVK on compatible Mali devices. No driver is bundled.

The runner checks that the selected library actually loaded and found a Vulkan 1.1 GPU before
giving Box64 any commands. If that fails it uses Android's driver. After a startup crash the
existing safe-start logic also keeps the failed driver off until the player retries it. The same
happens when the driver stops working during play (`VK_ERROR_DEVICE_LOST`): the game closes, because
DXVK can't go on. OTXO does this with Mesa Turnip 26.0.0 R1 on an Adreno 650; HoloCure doesn't.

For a launch failure, look at `PortHub/<game>/Logs/game.log`; the start before it is in `game.prev.log`. Look for the
driver, the GPU features before the BC workaround, the D3D11 result and the first presentation.
Compare with a safe start on the same game files. Passing the driver test alone doesn't tell us
whether DXVK can draw the game.

## Drivers that lack what a PC has

Mali's drivers, for one, can't read PC textures and lack features that DXVK insists on. The runner fills in for them:

- **PC textures** (BC1 to BC7): `../hades-runner/bc_layer.c` stands between DXVK and the driver and converts each texture when it's uploaded, to plain pixels while a sixteenth of the device's memory lasts and then to ETC2, which every phone reads. BC4, BC5 and BC6H always become plain pixels.
- **Features** (`src/vk_gaps.c`): wireframe is drawn solid, only the first viewport is used, dual-source blending becomes single-source, and a multi-draw becomes several draws. A shader that names clip or cull distances without using them loses the name.
- **Shaders:** Mali gives wrong results for a composite constant made of specialization constants, so it becomes a specialization constant itself. Found by [leegao](https://leegao.github.io/winlator-internals/2025/08/10/OpCompositeConstant.html) for Winlator.

The log names each stand-in a game really uses (`[gaps]`, `[bc]`). To try them on a device that needs none:

```sh
adb shell setprop debug.porthub.bc 0      # as if the driver couldn't read PC textures
adb shell setprop debug.porthub.gaps 1    # as if it had none of the features
```

Tested on a Redmi phone with a Mali-G68 MC4: OTXO's first level and HoloCure's intro run at 56 to 60 FPS.

## Building

Build Box64 0.4.4 for Android first, as in `../unity-runner/il2cpp/build.sh`. Use the same
[AdrenoTools](https://github.com/bylaws/libadrenotools) checkout as `../gpu-probe/build.sh`
(commit `8fae8ce254dfc1344527e05301e43f37dea2df80` with its submodule). That script builds
the two hook libraries already shipped in PortHub. With CMake and Ninja:

```sh
ANDROID_NDK=<android-ndk-r27c> BOX64=<box64 source tree> ADRENOTOOLS=<checkout> sh build.sh
```

This writes the library into `app/src/main/jniLibs`. The two DXVK files are in `app/src/main/assets/windows` and come unchanged from DXVK's 1.10.3 release.

Rebuild the native library before assembling PortHub. Gradle builds the Java template but
doesn't build the native runner. To test loader selection and fallback on Linux with Vulkan headers:

```sh
cc -I"$ADRENOTOOLS/include" test_vk.c src/windows_vk.c -Wl,--wrap=dlopen,--wrap=dlsym -ldl -o /tmp/windows-vk-test
/tmp/windows-vk-test
```

## Adding a game

1. Check that the program is x64 and imports `d3d11.dll`. A 32-bit game won't run.
2. Copy the `holocure-windows` recipe and change the folders and the program's name.
3. Start the game and read its log. `[pe] missing` lists Windows functions the runner doesn't have; most are never called. The last lines before a crash usually name the one that matters.
4. Check where the saves land, that leaving and returning keeps the picture, and the speed in a busy level. Speed depends on the processor: one thread of the game does most of the work.
