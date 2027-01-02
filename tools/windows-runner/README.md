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

## Message polling

`PeekMessageW` handles sent-only checks (`PM_QS_SENDMESSAGE`) immediately. The runner calls the window procedure synchronously for `SendMessageW`, so these checks leave posted input in the queue. Only `PM_REMOVE` consumes a matching message.

For an empty queue, each thread gets four immediate checks. Further checks less than 60 microseconds apart request sleeps of 25, 50 and then 100 microseconds. The runner checks for new input after waking. A nonempty queue or a longer gap resets the delay. This keeps brief polls cheap while allowing a frame loop to rest between frames.

## XAudio2 streaming

The shared runner handles `XAudio2Create` on XAudio2 2.8, 2.9 and the 2.9 redistributable. The redistributable also accepts ordinal 1. WASAPI and XAudio2 use the same AAudio stream setup with separate output streams. No audio DLL download or player configuration is needed.

The current path targets games that mix their own sound and submit PCM buffers. Each engine supports one mono or stereo mastering voice, up to 32 source voices, and one engine callback. Mono and stereo PCM16 and float32 sources use a bounded queue of 64 buffers per voice. A Box64 worker runs the callbacks and mixes 10 ms blocks at 48 kHz with per-voice and per-channel gains. Voices at another rate are interpolated. Buffers stay owned by the guest until completion or voice destruction.

Unreal prepares only one 21 ms block ahead. On a slow device its sound thread misses blocks and sends silence instead, which stutters. The runner can't see that: its queue is never empty. *Queen's Domain* on a Mali-G68 lost 863 blocks in three minutes, and 88 and 5 in two runs with these lines in `Saved/Config/WindowsNoEditor/Engine.ini`, for about 0.1 s more delay. No Set up writes them yet:

```ini
[/Script/WindowsTargetPlatform.WindowsTargetSettings]
AudioNumBuffersToEnqueue=6
```

Submixes, custom device selection, effects, compressed formats, looping, pitch changes, deferred operations and custom routing are unsupported. See the [optional audio probe](smoke/README.md) for a device check.

Unreal mutes a game whose window isn't in front. It asks `GetWindowThreadProcessId` whether the front window is its own, so that has to name the game's process. For a silent game, look for `[xaudio] AAudio accepted first non-silent mix` in `game.log`. Without that line the game itself sends silence.

## Screen

The layer the game draws to is marked opaque in `GameActivity.java`. Windows ignores the alpha a game leaves in its picture, and Unreal leaves 0 for its world. The AYN Thor showed that as black, with only the menus and the HUD visible.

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

For a launch failure, keep `PortHub/<game>/Logs/game.log` before starting again. Look for the
driver, the GPU features before the BC workaround, the D3D11 result and the first presentation.
Compare with a safe start on the same game files. Passing the driver test alone doesn't tell us
whether DXVK can draw the game.

Mesa Turnip starts with `TU_DEBUG=sysmem`, as [DroidDeck](https://github.com/The412Banner/DroidDeck)
does for its games. Turnip then draws straight to memory instead of tile by tile. Without it,
Queen's Domain lost the device during startup on the Adreno 650. With it, the first beach runs at
23 to 24 FPS, against 20 with Qualcomm's driver. A `TU_DEBUG` that is already set is kept.

Qualcomm's driver crashes while creating a framebuffer with more than 30 layers when the pass stores
its attachments and everything fits in tile memory (seen on an Adreno 650, driver 512.746). Unreal
draws its 32-layer color lookup table that way. On Adreno the runner creates such a framebuffer with
a compatible pass that stores nothing, and still draws with the real pass. The log says so once.

With Qualcomm's own driver, from version 512, the runner also masks the Vulkan property
`shaderDenormFlushToZeroFloat32` (needed on an Adreno 650 with 512.746 and an Adreno 740 with 512.676). DXVK can pass a layer index between shader stages as the
bits of a float. Flushing those tiny values to zero leaves the other slices of a volume texture
black. Affected games can draw the HUD but lose the scene when applying the color lookup table.
The other float controls and other drivers, Turnip included, keep their reported values.

On an Adreno 740 (device `0x43050a01`, Qualcomm driver 512.676.53), sparse UI draws over a
loaded color target can repeat a tile and show red noise. Queen's Domain sometimes shows two
copies of its menu after Quit to Title. The runner clears the upper-left pixel to opaque black
before inline draws in matching screen-sized BGRA8 passes. This touches the first tile without
replacing the game's pipeline. The pixel stays black if the game leaves it uncovered. The match
uses the pass layout and dependencies, so a screen-sized offscreen pass with the same properties
can also match. Other driver versions keep the original behavior.

For a regression check, look for `Adreno overlay first-tile workaround active` once in the log.
Start a fresh slot, skip the intro, walk past the beach and quit to title twice in one session.
Check several seconds of the animated menu each time and move the selection. A single frame or
the startup menu alone can look correct even when later frames repeat.

DXVK creates its state cache in the app's private Windows directory beside the extracted
DLLs. Opening it on removable storage can stall startup. The runner uses the same private
directory for its Vulkan pipeline cache. An existing DXVK path override takes precedence
for the state cache. An upgrade can start with cold caches. Game files and saves stay in
place.

When the game supplies no pipeline cache, the runner shares one across graphics and compute
pipelines. A single background thread takes snapshots and
writes them at checkpoints and on pause, only after successful pipeline creation. Before the
first regular save, 15 seconds of accumulated compilation time also triggers a snapshot.
This can preserve work during a long first frame. Parallel calls count separately toward that
threshold and the per-frame pipeline time in the log. Repeated requests coalesce. The writer
compares equal-sized snapshots in 64 KiB chunks and skips byte-identical writes. The device waits
for the writer on teardown. A failed write leaves the previous file usable. The cache and its
temporary file are each limited to 64 MiB. The writer can hold one snapshot of that size in RAM.
The filename includes the GPU and driver version, and the runner checks the cache UUID on load.

### What limits Queen's Domain

Measured on a Retroid with an Adreno 650 at the first beach, standing still, one change at a time
from a fresh start. The GPU is about 95% busy at its highest clock, so changes to the CPU side can't
show up here. The game draws its world at a low resolution and scales it up, so a lower screen
resolution doesn't help either.

| Change | FPS |
|---|---|
| None, Qualcomm 512.746 | 20.1 to 20.3 |
| Turnip 26.0.0 R1 with `sysmem` | 23.0 to 24.2 |
| Color attachments not always stored (`KD_FORCE_STORE=0`) | 20.2 to 20.3 |
| `BOX64_DYNAREC_STRONGMEM=0` | 20.1 to 20.3 |
| GameNative's Box64 block settings (`BIGBLOCK=3`, `FORWARD=512`, `CALLRET=1`) | 20.1 to 20.3 |
| DXVK's `d3d11.relaxedBarriers` | 20.2 |
| World drawn at half size | 19.2 to 19.9 |
| Shadows off | 21.8 to 22.5 |

The first 300 frames are left out because they include the fade-in. None of the changes without a
gain are in the runner.

On an AYN Thor (Adreno 740) the same place is limited by the processor and by memory. With 7 GB in
use, part of the game sits in swap, so the first minute or two runs at 17 to 33 FPS. After that:

| Barriers | Qualcomm 512.676 | Turnip 26.0.0 R1 with `sysmem` |
|---|---|---|
| Level 1 everywhere | 32 (one settled run) | 34 to 35 |
| The game's own list (see Memory order) | 36 | 38 to 41 |

Compare long runs only: short ones showed
anything from 16 to 38 for the same settings.

A Mali-G68 (Android 13, with the BC6H textures of `../hades-runner/textures.c`) draws everything right
but reaches only 7 to 9 FPS, limited by its GPU.

### Measuring translation during a level load

Build with `WINDOWS_PROFILE_JIT=ON ./build.sh` for a diagnostic run. This
uses the same Box64 instance and needs no game settings or extra files.
From the second present onward, gaps of at least 500 ms get a `[jit]` line
in the game log with the same frame number as the slow frame report.

* **main CPU** measures CPU time on the thread that entered the Windows
  executable, including native calls. The presenting thread can be different.
* **lookup** counts calls into Box64's block lookup path on the main thread
  and reports their elapsed time. Direct jumps between blocks bypass it.
* **fill** counts calls to build blocks on that thread and reports elapsed
  time. A lookup can include a fill. A fill attempt can fail or retry.
  A long lookup with few builds is a reason to check validation and locks
  before tuning compilation. A high main CPU time with little lookup time
  calls for sampling the translated blocks and native imports.
* **other fills** counts build calls from all other threads.
* **reads** reports the main thread's `ReadFile` calls, MiB returned,
  elapsed time and CPU time, including retries and synchronous cursor
  updates. **slow reads** counts the subset taking at least 1 ms each
  and reports their combined time. Read CPU is part of **main CPU**.
  Elapsed time can include scheduling delays as well as storage waits.

The timings overlap. A call spanning two frames contributes to the frame in
which it completes. Counts near a present boundary are approximate. Compare
the same route on the first and second launch, then rebuild without the
option for performance comparisons. The default build has no profiling hooks.

### Windows import calls

The NDK assembles a few small Windows x64 functions from `src/leaf_imports.S`
into the runner as data. Box64 can translate them alongside the game without
switching to native code for each call. They use the same GS thread data as
the C implementations for TLS, the thread ID and last error. Short copies
load both ends before writing, including for overlapping moves.

For a critical section or SRW lock the translated code tries one atomic
compare and exchange. On success it records the owner and depth for a
critical section or updates the SRW reader count or writer flag. Recursion,
contention and failed exchanges go through the native acquire functions.
Releases stay native so they always check whether to wake a waiter.

At startup the runner resolves the entries in `src/leaf_imports.inc` and
registers one read-only guest code page. Direct imports and `GetProcAddress`
select by resolved table entry. Larger copies still use the original native
bridge, as does every call if the page cannot be set up. This follows
[Droid Deck's approach](https://github.com/The412Banner/DroidDeck/blob/3f3b4618436bddd0bf3ef33cf50d589afea2c500/docs/development/proot-performance.md#the-fast-path-prototype)
of handling common calls locally with a fallback. The Windows runner uses
the existing Box64 instance and needs no extra runtime files.

### Archive read checks

The Windows smoke program repeats pairs of adjacent 16 KiB OVERLAPPED reads
from its own executable. It checks the contents against a single larger read,
the byte after the buffer, completion counts, a short read at EOF and the
file position. This check runs when the probe executable is at least 32 KiB.

### Worker waits

The Windows runner uses Android threads. A creator waits on a private condition
until the new thread publishes its ID, before it enters the DLL loader. Each
contended SRW lock or condition variable registers a waiter in a bucket derived
from its address. An empty bucket lets an unlock skip the kernel wake. The actual
wait and wake still use the original address. The smoke test checks thread IDs,
recursive critical sections, spin count round trips, and shared and exclusive
lock handoff and timeout. Four workers also check for lost updates and missed
wakes across 16,384 critical section acquisitions.

### Memory

The Windows runner tracks virtual reservations in address order. A lookup first finds a
block and then a reservation within it. Each block holds up to 128 ranges. Splitting full
blocks and combining sparse neighbors keeps most changes local while the memory lock is held.
The backing mappings, alignment, page protections and release behavior stay the same.

Replaying 116,645 reservation changes from two Queen's Domain trips on the Thor reduced
explicit copies of index entries and pointers from 24,628 MiB to 91 MiB. The first level
load accounted for 5,715 MiB before and 28 MiB after. This measures work in the index.
It excludes allocator internals and says nothing about how much game memory stays live.

The Windows runner releases temporary pipeline buffers with `munmap` after each load or
snapshot. Before allocating a snapshot it checks whether Android would have less than
one eighth of RAM available, with that reserve bounded to 640–2048 MiB. This uses
[Droid Deck's low-memory floor](https://github.com/The412Banner/DroidDeck/blob/3f3b4618436bddd0bf3ef33cf50d589afea2c500/docs/development/low-memory.md).
A deferred write leaves the existing file intact and the cache eligible for the next
checkpoint. Android's low-memory callback asks the native allocator to release unused pages.
The runner leaves graphics heap sizes and swap policy alone.

`K32GetProcessMemoryInfo` reports the app process's RSS, peak RSS and page faults.
Private commit is estimated as anonymous resident memory plus private swap. Its peak
is the largest sample seen so far. This includes the translator and Android runtime.
It excludes file-backed mappings from the estimate and leaves Windows kernel pool
counters at zero.

At the beach *Queen's Domain* holds about 3.7 GB of its own and 1.8 GB for graphics. An 8 GB device then
has 0.1 to 0.5 GB left, so Android may close the game, above all with other apps open. The use stayed flat
over an 8 minute walk, so nothing leaks. Two settings made no difference on the Retroid: reporting a quarter
of the RAM as graphics memory (`dxgi.maxDeviceMemory`, 1810 instead of 1856 MB) and Unreal's
`r.Streaming.PoolSize=400` (1826 MB).

## Drivers that lack what a PC has

Mali's drivers, for one, can't read PC textures and lack features that DXVK insists on. The runner fills in for them:

- **PC textures** (BC1 to BC5 and BC7; not BC6H): `../hades-runner/bc_layer.c` stands between DXVK and the driver and converts each texture when it's uploaded, to plain pixels while a sixteenth of the device's memory lasts and then to ETC2, which every phone reads.
- **Features** (`src/vk_gaps.c`): wireframe is drawn solid, only the first viewport is used, dual-source blending becomes single-source, and a multi-draw becomes several draws. A shader that names clip or cull distances without using them loses the name.
- **Shaders:** Mali gives wrong results for a composite constant made of specialization constants, so it becomes a specialization constant itself. Found by [leegao](https://leegao.github.io/winlator-internals/2025/08/10/OpCompositeConstant.html) for Winlator.

Unreal games (`*-Shipping.exe`) get ETC2 from the start. With the sixteenth,
Android closed *Queen's Domain* on an 8 GB phone as its first beach loaded.

The log names each stand-in a game really uses (`[gaps]`, `[bc]`). To try them on a device that needs none:

```sh
adb shell setprop debug.porthub.bc 0      # as if the driver couldn't read PC textures
adb shell setprop debug.porthub.gaps 1    # as if it had none of the features
```

Tested on a Redmi phone with a Mali-G68 MC4: OTXO's first level and HoloCure's intro run at 56 to 60 FPS.

## Building

Apply `box64-volatile.patch` to the Box64 0.4.4 source (`patch -p1 < box64-volatile.patch`), then build it
for Android as in `../unity-runner/il2cpp/build.sh`. The other runners behave the same with or without the patch. Use the same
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

x86 threads see each other's writes, and their own reads, in order. ARM threads don't have to. The runner
sets Box64's `BOX64_DYNAREC_STRONGMEM` to 1. The Android startup test sends 1.6 million messages between two
threads and counts those whose flag arrived before their data. It does so twice: with plain reads, and with a
fence between the two reads, so that only the writer can cause a miss.

- **Writes** arrive in order. With fenced reads an AYN Thor counted 0 in 31 runs, at every level from 1 to 4.
  The test fails if this reaches 50.
- **Plain reads** can still swap, and no level stops that fully. The Thor's newer cores counted 0 to 886 at
  level 1, 3 to 676 at level 2, 6 to 236 at level 3 and 3 to 46 at level 4. A Retroid Pocket 5 counted 0 to 4
  at level 1 (176 to 1326 at level 0, Box64's default). The test only reports this number.

If a game with many threads still crashes at random, try level 4 before looking for a missing call. It makes
swapped reads rarer, but doesn't rule them out.

Level 1 puts barriers around nearly all code that writes. Programs built with Visual Studio 2019 or later
usually carry a list of the accesses that need order (volatile metadata, also used by Windows on ARM).
The runner hands it to Box64, which then puts a full barrier before and after those accesses and none
elsewhere in the listed code. Code outside the list keeps level 1. The list covers 80% of *Queen's Domain*'s
code, 19% of *OTXO*'s and 7% of *HoloCure*'s. `BOX64_DYNAREC_VOLATILE_METADATA=0` turns this off.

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
