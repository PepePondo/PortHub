# Windows runner fixtures

Use 64-bit Windows with x86 support, LLVM-MinGW (both targets) and the system shader compiler. From this folder in PowerShell run

```powershell
./build32.ps1 -Bin <llvm-mingw-bin> -Out <new-scratch-folder>
```

The script runs hello, rewrite, bench32, io_thread, dynamic and exception twice, first natively, then through the PE32 mapper at a different address using Windows imports. The second pass executes the input inside map32. Use only the self-built fixtures. It also checks truncated and malformed images, module lookup, hidden ANSI and Unicode windows, audio header transitions and SDK layouts on both architectures. process32 tests the module adapter with host allocation and UTF conversion. Expect deliberate missing-export and loader diagnostics. The repeated OptionalProbe lookup should produce one line. inspect32 maps an executable as non-executable data at its preferred base without running it. Missing relocations make that base mandatory. Run `inspect32.exe --imports <file>` separately on an executable or DLL for an offline list of static imports absent from the runner table. This cannot predict dynamic lookups, imports supplied by game libraries or which calls will actually execute.

Add `-Graphics` to test the COM converters against native Windows D3D9 in a hidden window. This requires a hardware D3D9 device. The host test calls the converters directly and replaces the Box64 execution boundary with Windows calls. It reads back colored and textured triangles, including an indexed draw. input_state checks device callbacks and polled state against synthetic snapshots. sound_mix exercises the PCM mixer without opening a sound device. Occlusion is expected. Only the device tests below exercise Box64, DXVK and Android presentation.

## Legacy runtime and helper DLL checks

The Windows build creates a small import library from crt32.def for the fixtures. This selects msvcrt.dll explicitly even on a UCRT toolchain. No system DLL is copied. Run only the guest builds listed below through PortHub. Start each in an empty writable fixture directory with the interpreter enabled, then repeat with the normal translator. Expect exit 0.

| Guest | What to check |
|---|---|
| paths32, handles32 | ANSI and wide paths, temporary files, file moves, enumeration, stream lengths, locks, handle output width, shared view lifetime and pipe byte counts. |
| runtime32, calendar32, startup32 | Guest environment expansion, locale callback, process and thread exit codes, leap dates, FILETIME conversions, time formatting and case comparisons. |
| reslookup32, modal32, monitor32 | Named RCDATA lookup, list messages by control ID and the current virtual display mode. |
| crt32, vararg32, jump32 | Guest allocations, comparator callbacks, temporary names, x87 returns, explicit varargs, formatting truncation and repeated jumps. |

math32 and frames32 are host models of the register stack and exception metadata. They exercise selected operations without Box64. Keep a real guest run of CRT callbacks, SEH3 filter selection, unwind and x87 calls on the device checklist. Retain the existing dispatch32 check separately.

## Retroid execution modes

For the opt-in build run each fixture in a fresh process with KD_I386_INTERPRETER=1, then with it unset. Check the actual mode in the entry and elapsed-time logs. Box64 must also have its dynarec enabled for the second run. Compare the same binary and device. Exit time includes waits for input. Use bench32 for a fixed workload.

Use an empty writable fixture directory for each run. Expect exit 0 for the following checks in both modes.

| Fixture | Coverage |
|---|---|
| io_thread | Codes 18–22 cover stream redirection, flushing, file search, ANSI path offsets and volume information. |
| basic32 | String helpers, signed rounding and atom references. The Windows reference uses local atoms. |
| heap32 | Codes 15–23 cover fixed and movable blocks, locking, discard and synthetic ANSI and wide file lists. |
| query32 | Codes 8–9 cover cross-page access checks and the main image subsystem version. |
| registry32 | Create, reopen and query a volatile current-user key, including a short buffer and a read-only handle. Run this guest only inside the runner. The host script uses the isolated adapter to avoid host registry writes. |
| common32 | Resolve common controls ordinal 17 and check empty image-list dimensions and destruction. The host adapter also checks failure when no printers exist. |
| profile32 | Create profile-test.ini, replace a key, delete one section, read the retained section and remove the file. A preexisting file causes exit 2. |

Run hello, rewrite and bench32 before io_thread. Expect exit 0 for all three. rewrite changes a guest function from 17 to 42, first using permission changes and then a writable guest code page. Codes 7 and 8 indicate a cache flush or second result failure. bench32 verifies five million integer rounds against 565410169 and writes elapsed microseconds to stdout. The runner also logs total guest time to stderr. Record three runs per mode.

## Android build for maintainers

1. Use the dependencies and build in the [runner README](../README.md). Set `PORT_HUB_I386=ON` when running build.sh, or pass `-DPORT_HUB_I386=ON` to CMake. The default is OFF. Rebuild libporthub_windows.so. Gradle alone uses the packaged library.
2. For all D3D9 fixtures, supply the **x64** d3d9.dll from the [DXVK 1.10.3 release](https://github.com/doitsujin/dxvk/releases/tag/v1.10.3) as `-PwindowsDxvk9=/absolute/path/to/x64/d3d9.dll` on the same Gradle invocation that builds PortHub. The template stage checks its SHA-256. The game app extracts the asset to private storage at startup. Keep generated libraries and APKs out of Git. The normal build omits the extra DLL. No DLL is needed from the player.
3. Use the existing Windows runner template with a separate empty test root, log and home for each fixture. Select just that executable as the desktop executable. Rebuild the test game after changing either the library or the template. Keep cloud uploads disabled.

## Device sequence

Run in order and capture the revision, Android version, GPU, exit status and sanitized log. Stop at the first failure in each independent path.

| Fixture | Expected result |
| --- | --- |
| hello.exe | i386 entry marker and ExitProcess(0). The console line depends on stdout capture. |
| io_thread.exe | Guest thread and four-byte file round trip. Uses CREATE_NEW and deletes its own file on success. Codes 11-15 cover ANSI reopen, size, negative seek and partial read. Codes 16-17 check thread-local storage. |
| dynamic.exe | Resolve a process ID function and reject an absent export. Codes 5-7 check clocks, 8-9 startup data and paths, 10 LoadLibraryExA. Exit 0. |
| exception.exe | Expect one vectored callback and exit 0. Exit 1 means registration failed, 2 means removal or delivery failed, 14 means an unhandled software exception. |
| unwind32.exe | Raise through FS registration records and unwind to the second frame. Expect exit 0. Codes 1 and 2 indicate dispatch and unwind failures respectively. |
| catchthread.exe, catch1.exe, catch2000.exe, catch20000.exe | Catch via RtlUnwind and transfer control without returning from the handler. Expect 0, including worker result 42. Exit 2 means bad catch, 3 means thread failure or timeout, 4 means bad worker result. |
| catchwnd.exe | Catch 2,000 exceptions across four nested window calls. Expect 0. Exit 2 means bad catch, 3 means subsequent dispatch failed, 4 means wrong count and 5 means window setup failed. |
| env32.exe | Verify ANSI and Unicode snapshots survive variable changes and can be freed separately. Expect 0. Codes 1-4 indicate setup, conversion or short buffers, 5 snapshot lifetime and 6 deletion. |
| filter32.exe | Invoke a top-level exception filter directly and terminate only the fixture process. Expect exit 0. Exit 1 means a callback mismatch and 2 means self-termination returned. |
| wait32.exe | Check suspended worker startup, wait-any ordering, wait-all event consumption and mutex ownership. Expect 0. Codes 1-3 indicate setup or polling, 4-7 worker handoff or ownership. |
| startup32.exe | Resolve five interlocked calls and compare ANSI and Unicode version layouts. Expect 0. Codes 1-3 indicate lookup or atomic behavior, 4-5 version reporting, 6-12 code page or UTF conversion errors and 13-16 character classification or case conversion. Codes 17-21 cover locale, directory sizes, error mode and legacy handle count. |
| query32.exe | Codes 8-9 check spans crossing protection boundaries and the PE subsystem version.  Check guest page size and query image, stack, reserved, committed, protected and released memory. Expect 0. Exit 1 means system info, 2-3 image/stack and 4-7 allocation state. |
| basic32.exe | ANSI strings, signed MulDiv rounding and atom references. Expect 0. Host reference uses Windows local atoms. The guest imports the global APIs with process-local scope. |
| heap32.exe | Codes 15-21 check local and global handles, resize, lock counts and discarded blocks.  Check process and private heap handles, zero initialization, reallocation and 512 live blocks. Expect exit 0. Codes 1-3 indicate setup, 4-6 resizing/freeing, 7-9 reuse or teardown, and 10-12 validation or enumeration. |
| access32.exe | Retry a protected read then write via a vectored handler. Expect 0 in both modes. Codes 1-3 indicate setup/protection errors, 4-5 incorrect resumption and 6 cleanup failure. |
| services32.exe | Expect exit 0. Codes 1-4 cover recursive locking, event wakeup, contention and the guard word. Codes 5-6 cover clock periods and COM apartment state. |
| modal32.exe | End a resource dialog during initialization, with no prompt. Check child IDs, parent, tab stops and list selection. The host adapter also verifies WinHelpA reports ERROR_NOT_SUPPORTED without opening a file. Expect 0. |
| modalui32.exe | Rebuild the APK and library. Select Blue and press Use. Expect exit 0 after a selection change and button command. Cancel or another selection returns 7. |
| dialog32.exe | With the rebuilt Android template, choose No in the harmless Yes/No/Cancel prompt. Expect exit 0. Exit 1 means no dialog result and 2 means another choice. |
| fontscreen32.exe | With the updated Android template, expect white bold “PortHub 32” centered on a dark background for three seconds. Exit 0. Codes 3-6 indicate setup, text drawing, cleanup or window closure. |
| gdiscreen32.exe | Rebuild GameActivity and the library together. Check the log for `GDI posted`. With a window, expect red and green above blue and white for about three seconds, then exit 0. No DXVK required. Codes 3-5 setup, 6-7 display, 8 cleanup. |
| msgfilter32.exe | Host-only simulation of the guest message callback chain. Checks forwarding order, self-removal and rejection of foreign threads. |
| dde32.exe | Local parameter packing and reuse, 256 iterations without sending messages. Expect 0. |
| format32.exe | Check cdecl wsprintfA with mixed strings and DWORDs, and both CharUpperA forms. Expect 0. |
| menu32.exe | Nested menus, command lookup, check and enable flags, label changes and destruction. Expect 0. Code 7 checks a nested MENU resource. Codes 9-10 test shared icon and cursor identity and checkmark bitmap round trips. No visual menu test. |
| gdi32.exe | Memory DC, padded top-down BGR24 DIB, bottom-up 32-bit readback and cleanup. Expect 0. Codes 1-3 indicate setup, 4-8 pixels, 9 cleanup, 10-13 scaled or clipped SRCCOPY, 14-15 bitmap metadata and 16 memory DC capabilities. Codes 17-19 cover font selection, metrics and ANSI/Unicode widths. Codes 20-22 check DrawText bounds, clipping and visible ink. Codes 23-26 check character placement and a bounded grayscale glyph mask. Codes 27-29 cover outline size, name offsets and Latin charset queries. Codes 30-32 cover viewport offsets, clipping and nested SaveDC/RestoreDC. Code 33 checks PE string tables and short buffers. Codes 34-35 check indexed bitmap resources and monochrome scanlines. Code 36 checks system brush fills. Code 37 checks tab stops and disabled text. Run in the activity with the updated Java template. |
| window32.exe | Unicode window receives create, size, sent and posted messages. Guards survive. Quit code 17 is consumed and the program exits 0. Codes 6-8 cover geometry and messaging, 9-12 cover coordinate transforms, device caps, visibility and destruction. Codes 13-15 check class metadata, window ownership, paint structure bounds and class release. Codes 16-18 check resize, signed screen offsets, point bounds and rectangle mapping. Codes 19-21 cover captions, enable state, user data and callback forwarding. Codes 22-23 cover validation and filtered message retrieval. Codes 24-25 check scroll ranges, position clamping and masked reads. Codes 26-29 check class lookup, properties, registered messages and deferred placement. Codes 30-32 check desktop geometry, mouse capture and keyboard focus. Code 33 checks work area, menu checks and borderless bounds. Code 34 checks a resource accelerator and WM_COMMAND. Code 35 checks owner popup requests. |
| ansi32.exe | Same checks with RegisterClassExA and ANSI messages. Expect exit 0. |
| dll32.exe | Put leaf32.dll and branch32.dll next to this fixture only. Expect leaf then branch mapping, TLS callbacks, a forwarded export, ordinal 7, a separate thread value and exit 0. Codes 1-4 are module and export checks, 5-6 TLS data and thread checks, 7 release, 8 thread notification opt-out, 9-13 initialization. |
| optional32.exe | Without absent32.dll, expect two missing imports (OptionalOne and OptionalTwo), then normal entry and exit 0. |
| missing32.exe | Same two startup diagnostics, then a call to absent32.dll!OptionalTwo, guest return address and intentional exit 13. |
| controller.exe | Press and release A, then move the left stick horizontally above half travel. After 30 seconds codes 10, 11, 12 identify the pending step. |
| tone.exe | Press A within 30 seconds. Listen for one continuous quarter-second 480 Hz tone across twelve queued buffers. Report clicks or gaps. Codes 4 to 7 indicate open, submit, drain or close failure. Codes 9 to 12 cover per-stream volume, pause, reset and restart. |
| directinput.exe | Press D-pad Down, A, B in order within 30 seconds. Codes 10 through 15 cover setup and polling, 16 checks keyboard and mouse enumeration, 17 checks the background policy, 20 through 22 identify the pending press. |
| directsound.exe | Listen for a quiet 400 Hz tone on the left then 600 Hz on the right. Codes 10 through 14 cover setup and buffer writes, 15 playback, 16 status or timeout, 17 device caps, 18 the 44.1 kHz primary format round trip. |
| triangle9.exe | Red, green and blue triangle on a dark background for 300 presents. Log CreateDevice and the first Present result. |
| texture9.exe | Teal and purple checkerboard triangle. Codes 8 to 10 indicate creation, lock or upload failure. |
| caps9.exe | Colored triangle after device reset. Capture adapter and capability failures (11 through 15). |
| indexed9.exe | Teal and purple checkerboard triangle using vertex and index buffers. Capture buffer and draw failures (16 through 19). |
| mip9.exe | Four DXT1 levels, cyan and magenta blocks on a triangle. Codes 20-23 indicate create, lock, unlock or bind failure. |
| shader9.exe | Orange triangle on a dark background using vertex and pixel shaders and a render-target texture. Codes 24-29 cover device, shader creation, binding, surface setup, drawing and presentation. Exit 31 means the surface readback or lock failed. Exit 32 means unlock failed or the center pixel was not orange. |

Run hello first even on a headless device. A failure before the entry marker can mean that an unrelated prebound gate is unavailable. Record the first unsupported DLL and function. DirectInput exit 20 without button presses means setup reached the polling loop.

For retail startup, capture the first unavailable module, unsupported export or dynamic ordinal and the following exit or next milestone. Optional probes can fail during healthy startup. Redact personal paths. For exit 12 include the first failing log line. An unsupported COM method stops the runner and logs the interface and guest return address. For D3D9, include the zero-based method slot so the missing call can be matched to the SDK vtable. A fixture can also return 12 independently.

For the caught-exception regression, run catchthread, catch1, catch2000 and catch20000 first. Then run exception, unwind32, access32 and services32. Repeat the sequence with the interpreter flag unset. Record the first failing executable, mode, exit code and guest instruction address. Exit 14 indicates an unhandled exception or invalid recovery state. A native crash or timeout is also a failure.

The opt-in build uses the Box64 v0.4.4 source matching the built objects. CMake generates a local copy of the signal handler in the build directory and inserts the PE32 handoff after Box64 handles its own page faults. No change to the Box64 checkout is needed. access32 checks data reads and writes. Instruction fetch faults, full C++ runtime behavior and recovery through actual window and DLL callbacks still need device coverage.

D3D9 supports a single rendering thread and full and partial locks of managed BGRA, BGRX and DXT1/3/5 textures and compatible surfaces, plus BGRA/BGRX render-target textures. DirectInput 8 supports immediate keyboard and relative mouse state. Test physical input and touch separately. DirectSound mixes mono or stereo PCM8/16 to stereo 48 kHz without hardware acceleration, notifications, effects or 3D sound. WinMM supports one callback-free PCM16 stream. XInput polls slot zero. The window adapter supports a single top-level ANSI or Unicode class. Unresolved static imports get diagnostic stop gates. Dynamic GetProcAddress probes still return NULL on failure. DLL lookup is limited to the game folder and built-in adapters. Detached DLLs retain their mappings until process exit. Delay imports, arbitrary nonlocal jumps without RtlUnwind and D3D11 remain open. triangle11.exe is a Windows reference test only.

Retest x64 HoloCure and OTXO separately on Retroid, Thor and Mali. Check touch and controller separately and verify save reload after exit, Home and rebuild. No retail game recipe is enabled by these fixtures. A fixture pass does not establish a fresh PortHub Set up or gameplay.
