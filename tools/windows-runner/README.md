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

## XAudio2 streaming

The shared runner handles `XAudio2Create` on XAudio2 2.8, 2.9 and the 2.9 redistributable. The redistributable also accepts ordinal 1. WASAPI and XAudio2 use the same AAudio stream setup with separate output streams. No audio DLL download or player configuration is needed.

The current path targets games that mix their own sound and submit PCM buffers. Each engine supports one mono or stereo mastering voice, up to 32 source voices, and one engine callback. Mono and stereo PCM16 and float32 sources use a bounded queue of 64 buffers per voice. A Box64 worker runs the callbacks and mixes 10 ms blocks with per-voice and per-channel gains and basic rate conversion. Buffers stay owned by the guest until completion or voice destruction.

Submixes, custom device selection, effects, compressed formats, looping, pitch changes, deferred operations and custom routing are unsupported. See the [optional audio probe](smoke/README.md) for a device check.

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

Qualcomm's driver crashes while creating a framebuffer with more than 30 layers when the pass stores
its attachments and everything fits in tile memory (seen on an Adreno 650, driver 512.746). Unreal
draws its 32-layer color lookup table that way. On Adreno the runner creates such a framebuffer with
a compatible pass that stores nothing, and still draws with the real pass. The log says so once.

On the Adreno 650 with driver 512.746 the runner also masks the Vulkan property
`shaderDenormFlushToZeroFloat32`. DXVK can pass a layer index between shader stages as the
bits of a float. Flushing those tiny values to zero leaves the other slices of a volume texture
black. Affected games can draw the HUD but lose the scene when applying the color lookup table.
The other float controls and driver versions keep their reported values.

When the game supplies no pipeline cache, the runner shares one across graphics and compute
pipelines in the game's working directory. A single background thread takes snapshots and
writes them at checkpoints and on pause, only after successful pipeline creation. Before the
first regular save, 15 seconds of accumulated compilation time also triggers a snapshot.
This can preserve work during a long first frame. Parallel calls count separately toward that
threshold and the per-frame pipeline time in the log. Repeated requests coalesce. The writer
compares equal-sized snapshots in 64 KiB chunks and skips byte-identical writes. The device waits
for the writer on teardown. A failed write leaves the previous file usable. The cache and its
temporary file are each limited to 64 MiB. The writer can hold one snapshot of that size in RAM.
The filename includes the GPU and driver version, and the runner checks the cache UUID on load.

For a launch failure, keep `PortHub/<game>/Logs/game.log` before starting again. Look for the
driver, the GPU features before the BC workaround, the D3D11 result and the first presentation.
Compare with a safe start on the same game files. Passing the driver test alone doesn't tell us
whether DXVK can draw the game.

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

## Windows startup

Keep `windows.root` at the install directory. `windows.exe` may point to a nested executable, for example
`Example/Binaries/Win64/Example.exe`. Use forward slashes in the recipe. The runner supplies the Windows
module path and quotes it in the command line when it contains spaces.

Optional `windows.arguments` is the single-line text after the executable, with Windows quoting. For example,
`"arguments": "Example -windowed"` passes two arguments. Omit it for the existing games. WinMain gets the
argument text alone, while the narrow CRT gets writable argument strings including the executable. Wildcard
expansion is unsupported. Only use a launch path that preserves the game's ownership and prerequisite checks.

### Game libraries

Optional `windows.libraries` lists x64 DLLs already present in the player's store download. For example,
`"libraries": ["Engine/Binaries/Physics.dll", "Engine/Binaries/Core.dll"]`. Use exact file spelling
relative to `windows.root`, forward slashes and unique DLL filenames (case insensitive). The limit is
32 paths of up to 511 printable ASCII characters each. Setup and Build again check that they are present.
There is no additional download, copy or player configuration.

The runner opens only those relative paths, without following symlinks. It maps the files as guest PE
images, binds direct imports between them, then runs TLS callbacks and DLL_PROCESS_ATTACH in dependency
order before entering the executable. For delay imports, list dependencies first if their initialization
order matters. LoadLibrary and GetModuleHandle look up a preloaded image by filename. GetProcAddress
returns its x64 export by name or ordinal. Missing declared exports never fall back to unrelated shims.

Images stay loaded for the process lifetime. Cyclic direct imports and export forwarding are unsupported.
There is no general DLL search or unloading. Keep platform, Steam and graphics integration with the
existing runner. Rebuild both the native runner and Windows template before testing a new recipe.

### Memory order

x86 threads see each other's writes in order. ARM threads don't have to. The runner sets Box64's
`BOX64_DYNAREC_STRONGMEM` to 1. The Android startup test sends 1.6 million messages between two threads
and counts those whose flag arrived before their data. On a Retroid Pocket 5: 176 to 1326 at level 0
(Box64's default), 0 to 4 at level 1, 2 or 3 at level 2, 0 or 1 at level 3, none at level 4. If a
game with many threads still crashes at random, try level 3 or 4 before looking for a missing call.

### Processors

Games get eight processors, one core each. Unreal counts its cores with
`GetLogicalProcessorInformationEx`. When that call failed it counted none and started no render thread,
but its workers still ran side by side, each taking itself for the render thread. They changed the
scene's lists at the same time and crashed at a different place each run.

### Video

There is no Media Foundation player, so `mfplay.dll` doesn't load. Unreal then skips its startup
movies, as it does on Windows N.

### MSVC and worker threads

The executable, declared libraries and DXVK register separate x64 exception tables. Each frame uses
the owning image's base for function lookup, filters and cleanup. The runner supports common MSVC
structured exception scopes (`__try`, `__except`, `__finally`) for software exceptions. C++ message
copying and destruction are separate from C++ throw and catch. `dynamic_cast` works on classes with
multiple, virtual and inaccessible bases. A failed cast to a reference returns null and is logged,
because it can't throw `std::bad_cast`. The MSVC C++ frame handlers, nested
or collided unwinds and translation of hardware faults remain unsupported.

Process-wide normal and quick exit callbacks have separate lists. Worker threads get their own TEB
and TLS data before calling guest code. Declared DLLs receive thread notifications in dependency
order on attach and reverse order on detach. A DLL with static TLS cannot opt out. DXVK retains its
own initialization path. The runner does not retrofit late DXVK TLS onto other running threads.
Unreal Engine startup remains unverified.

Run the startup and PE relocation tests on a 64-bit host from this folder with a C11 compiler.

```sh
cc -std=c11 -Wall -Wextra -Werror test_startup.c src/startup.c -o /tmp/test-startup
/tmp/test-startup
```

On Linux, run the whole suite with synthetic PE images, real pthreads and mock guest calls.

```sh
sh test_runtime.sh
```

`test_cast.cpp` compares the runner's `dynamic_cast` with Microsoft's on real compiler output. It needs
Windows and Visual Studio. The command is at the top of the file.

The [Android startup test](smoke/README.md) runs a synthetic x64 program and two DLLs through
an isolated PortHub build. It exercises the actual Box64 calls and needs no game files.

## Adding a game

1. Check that the program is x64 and imports `d3d11.dll`. A 32-bit game won't run.
2. Copy the `holocure-windows` recipe and change the folders and the program's name.
3. Start the game and read its log. `[pe] missing` lists Windows functions the runner doesn't have; most are never called. The last lines before a crash usually name the one that matters.
4. Check where the saves land, that leaving and returning keeps the picture, and the speed in a busy level. Speed depends on the processor: one thread of the game does most of the work.
