# Running PE32 on Android arm64

Keep the Android process, Box64 bootstrap and native functions 64-bit. Select the guest by the PE machine and optional header together (i386 / 0x10b versus AMD64 / 0x20b). Keep PE32+ on peload.c. Reject mismatches before mapping. Use the existing desktop setup, game root and separate player home. No Wine installation or user runtime selection.

## Image and address space

Reserve guest mappings below 2 GiB initially, without replacing existing mappings. Try the preferred base first. If it is occupied, require HIGHLOW relocations. Check file ranges and image RVAs separately, copy sections into zeroed memory and bind four-byte import slots. Reject unhandled TLS, ordinal imports and delayed loads until implemented. Register guest code with Box64. Keep stacks, TEB, PEB, callback stubs and guest allocations low. Use guest handle slots for opaque native objects. Never cast an Android pointer down to a guest address.

## Calls in both directions

Box64 0.4.4's src/emu/x64run.c selects i386 instructions with CS 0x23. Its wine/wow64/wowbox64.c demonstrates context and FS setup. The Android build has BOX32 disabled. Do not switch on the Linux i386 library wrappers or use the x64 shadow-space convention in embed.c. Enter with a low ESP and a four-byte return address. Use low Box64 bridges with explicit stack cleanup. For each import describe the calling convention, widths, handles and pointed-to layouts once. Resolve implementations through the existing shim tables. Read arguments after the return address, return integers in EAX or EDX:EAX, pop stdcall arguments and leave cdecl arguments for the caller. Fail closed for unknown signatures.

Each thread needs its own FS-based TEB, exception chain and saved emulator context. Restore nonvolatile registers and the caller's stack after nested guest callbacks. Port the x86 exception chain independently of the x64 unwind tables in dispatch.c.

## Test order

Start with a CRT-free console fixture. Compare file, memory, callback, thread and exception results against Windows. Then check window messages, controller input and a tone. For graphics, load matching x86 DXVK DLLs as PE32 modules. Convert pointer-bearing Vulkan structures and dispatch handles before calling the Android driver. Verify D3D11 and D3D9 triangles before selecting assets in DesktopBuilder. Preserve x64 HoloCure and OTXO. Require a fresh store setup, gameplay, sound, controller and save reload before claiming game support.
