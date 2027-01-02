# Running PE32 on Android arm64

Keep the Android process, Box64 bootstrap and native functions 64-bit. Select the guest by the PE machine and optional header together (i386 / 0x10b versus AMD64 / 0x20b). Keep PE32+ on peload.c. Reject mismatches before mapping. Use the existing desktop setup, game root and separate player home. No Wine installation or user runtime selection.

## Image and address space

Reserve guest mappings below 2 GiB initially, without replacing existing mappings. Try the preferred base first. If it is occupied, require HIGHLOW relocations. Check file ranges and image RVAs separately, copy sections into zeroed memory and bind four-byte import slots. Reject unhandled TLS, ordinal imports and delayed loads until implemented. Register guest code with Box64. Keep stacks, TEB, PEB, callback stubs and guest allocations low. Use guest handle slots for opaque native objects. Never cast an Android pointer down to a guest address.

## Calls in both directions

Box64 0.4.4's src/emu/x64run.c selects i386 instructions with CS 0x23. Its wine/wow64/wowbox64.c demonstrates context and FS setup. The Android build has BOX32 disabled. Do not switch on the Linux i386 library wrappers or use the x64 shadow-space convention in embed.c. Enter with a low ESP and a four-byte return address. Use low Box64 bridges with explicit stack cleanup. For each import describe the calling convention, widths, handles and pointed-to layouts once. Resolve implementations through the existing shim tables. Read arguments after the return address, return integers in EAX or EDX:EAX, pop stdcall arguments and leave cdecl arguments for the caller. Fail closed for unknown signatures.

Each thread needs its own FS-based TEB, exception chain and saved emulator context. Restore nonvolatile registers and the caller's stack after nested guest callbacks. Port the x86 exception chain independently of the x64 unwind tables in dispatch.c.

## Graphics and test order

The first D3D9 implementation uses the existing x64 DXVK path. Low COM proxies hold guest vtable addresses. The full-width interfaces stay in a private table. Each supported method declares its vtable slot and stdcall width in dx32_methods.def. Switch to the thread's x64 Box64 stack for the call, convert presentation parameters, interface outputs and locked texture pointers, then restore the i386 CPU state. This avoids another Vulkan structure converter. It also requires explicit support for each Direct3D method.

The PE32 registry and atom table last for one process. Only the current-user hive accepts writes. ANSI comparisons do not implement Windows locale collation. DragQueryFileA reads synthetic guest blocks with limited wide-character conversion. The runner does not deliver Android drag events. Standard controls are built in. Image lists support empty handles and size queries only. Printer calls fail because the runner has no spooler.

ANSI profile updates stage a replacement alongside the destination under the mapped game or player directory. Binary, UTF-16 and oversized input files (over 4 MiB) are rejected. File queries describe a single virtual C drive. Import counts include APIs with documented failure paths and cannot confirm startup or gameplay.

The loader provides a limited msvcrt.dll ABI. A supplied msvcr71.dll is still mapped as a guest image. The former uses cdecl callbacks and guest heap storage, with a writable data slot for _adjust_fdiv. Floating results use the guest x87 stack. The register and unwind models do not exercise translated execution.

The CRT supports the C locale and a subset of narrow formatting and scanning. String scans need a width. The output formatter supports integer and string fields within 1023 bytes. Time conversions use the current offset without historical daylight-saving rules. The GUI runner has no attached console or child process launcher. It cannot set the Android clock. File mapping supports unnamed non-executable views. Pipe peeking supports byte counts only. SEH3 filters and cleanup and legacy C++ unwind maps are experimental. Typed C++ catches are unsupported.

See the [test sequence](../tests/README.md) for coverage. Keep the interpreter and extra DXVK asset opt-in until Android testing establishes correctness. Verify the console, files, thread callbacks, window, controller, tone and D3D9 tests before gameplay. Preserve x64 HoloCure and OTXO. Require a fresh store setup, gameplay, sound, controller and save reload before claiming game support.

## Hitman Blood Money startup check

On the AYN Thor, both PE32 execution modes loaded the Steam edition's local game DLLs and then reported missing steam.dll (error 126). Installing the official client in a separate Android app does not give this runner a Steam session. Keep this case separate from the synthetic import tests.

For comparison, the official Windows Steam client in a separate Wine trial verified the same files and started the game in Offline Mode. A blank window appeared, Wine logged a stack overflow and the process exited before the menu. That trial used a different loader and graphics path. It does not verify PortHub D3D9 or establish a cause for the exit. This runner has no integrated Steam client and Hitman remains unsupported.
