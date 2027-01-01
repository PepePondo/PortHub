# Windows runner fixtures

Use 64-bit Windows with x86 support, LLVM-MinGW (both targets) and the system shader compiler. From this folder in PowerShell run

```powershell
./build32.ps1 -Bin <llvm-mingw-bin> -Out <new-scratch-folder>
```

The script runs hello, io_thread and exception twice. The first pass uses Windows. The second maps the executable at a different address using src/pe32.c in a native i386 harness. Both use Windows kernel32. Only use map32 on these self-built fixtures. It executes the input in the test process. The script also builds three interactive tests. The D3D11 shaders compile on the build machine. No generated files belong in the repository.

## Android handoff

For an isolated test build, add `-DPORT_HUB_I386=ON` to the Windows runner CMake configure command. Rebuild libporthub_windows.so. Use a separate empty test root and home for each fixture, with only that executable in the root. Launch via the existing Windows runner template, selecting that file as the desktop executable. Keep logging local. This is an interpreter experiment. Production builds keep the option off.

1. Run hello.exe. Expect the i386 entry marker, a console line if stdout is captured and ExitProcess(0). Check stdout is open if it exits 1.
2. Run io_thread.exe. Expect a guest thread, a four-byte file round trip and exit 0. A nonzero exit maps to a numbered check in the source. It uses CREATE_NEW and deletes its own scratch file after success.
3. Exception handling still needs x86 contexts. Expect rejection at an unsupported import for exception.exe. Do not report a pass unless the handler ran once and the process exited 0.
4. The remaining tests are Windows reference workloads until their guest APIs exist. For tone.exe press A on controller slot 0 within 30 seconds. Listen for a quiet quarter-second 480 Hz tone. For triangle11.exe and triangle9.exe look for a red, green and blue triangle for 300 presentations. Test D3D11 first. The current x64 DXVK DLLs cannot be loaded by these fixtures.
5. Retest x64 HoloCure and OTXO separately. Record the revision, runner option, Android version, GPU, complete sanitized failure log and exit status. Cover Retroid, Thor and Mali. Check touch and controller separately and verify save reload after exit, Home and rebuild. Keep cloud uploads disabled.

No game recipe is enabled. A fixture pass does not establish gameplay or a fresh PortHub Set up.
