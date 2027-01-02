# Supply a fresh scratch directory outside the repository. No visible windows or audio.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out, [switch]$Graphics)
$ErrorActionPreference = "Stop"
$cc = Join-Path (Resolve-Path $Bin) "i686-w64-mingw32-clang.exe"
$hostcc = Join-Path (Resolve-Path $Bin) "x86_64-w64-mingw32-clang.exe"
if (Test-Path -LiteralPath $Out) { throw "Choose a new scratch directory" }
$dir = (New-Item -ItemType Directory -Path $Out).FullName

function Invoke-FixtureCommand {
    param([string]$Tool, [string[]]$Arguments)
    & $Tool @Arguments
    if ($LASTEXITCODE) { throw "$Tool exited with $LASTEXITCODE" }
}

Push-Location -LiteralPath $dir
try {
    $flags = @("-Wall", "-Werror", "-Os")
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/wave_flags.c", "-o", "wave_flags.exe"))
    Invoke-FixtureCommand "./wave_flags.exe"
    Invoke-FixtureCommand $hostcc ($flags + @("$PSScriptRoot/inspect32.c", "$PSScriptRoot/../src/pe32.c", "-o", "inspect32.exe"))
    foreach ($compiler in $cc, $hostcc) {
        Invoke-FixtureCommand $compiler ($flags + @("$PSScriptRoot/dx_layout.c", "-o", "dx_layout.exe"))
        Invoke-FixtureCommand "./dx_layout.exe"
        Invoke-FixtureCommand $compiler ($flags + @("$PSScriptRoot/display_devices.c", "-o", "display_devices.exe"))
        Invoke-FixtureCommand "./display_devices.exe"
    }
    Invoke-FixtureCommand $hostcc ($flags + @("$PSScriptRoot/shaders.c", "-ld3dcompiler_47", "-o", "shaders.exe"))
    Invoke-FixtureCommand "./shaders.exe" @("shaders.h")
    if ($Graphics) {
        Invoke-FixtureCommand $hostcc ($flags + @("-I$PSScriptRoot/../../unity-runner/il2cpp/src",
            "-I.", "-Dgettid=GetCurrentThreadId", "-include", "windows.h", "$PSScriptRoot/adapter9.c",
            "$PSScriptRoot/../src/dx32.c", "-ld3d9", "-luser32", "-o", "adapter9.exe"))
        Invoke-FixtureCommand "./adapter9.exe"
    }
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/input_state.c", "$PSScriptRoot/../src/di32.c", "-pthread", "-ldinput8", "-ldxguid", "-o", "input_state.exe"))
    Invoke-FixtureCommand "./input_state.exe"
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/sound_mix.c", "$PSScriptRoot/../src/ds32.c", "-pthread", "-ldxguid", "-o", "sound_mix.exe"))
    Invoke-FixtureCommand "./sound_mix.exe"
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/dispatch32.c", "-pthread", "-o", "dispatch32.exe"))
    Invoke-FixtureCommand "./dispatch32.exe"
    $guest = $flags + @("-nostdlib", "-Wl,--entry,_start")
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/map32.c", "$PSScriptRoot/../src/pe32.c", "-o", "map32.exe"))
    foreach ($name in "hello", "io_thread", "exception", "dynamic", "rewrite", "bench32") {
        Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/$name.c", "-lkernel32", "-o", "$name.exe"))
        Invoke-FixtureCommand "./inspect32.exe" @("$name.exe")
        Invoke-FixtureCommand "./$name.exe"
        Invoke-FixtureCommand "./map32.exe" @("$name.exe")
        Write-Output "$name passed both ways"
    }
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/controller.c", "-lkernel32", "-lxinput1_4", "-o", "controller.exe"))
    # Deliberately unresolved imports. Map offline only on Windows.
    Invoke-FixtureCommand (Join-Path $Bin "i686-w64-mingw32-dlltool.exe") @("-d", "$PSScriptRoot/absent32.def", "-l", "absent32.a")
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/missing32.c", "absent32.a", "-lkernel32", "-o", "optional32.exe"))
    Invoke-FixtureCommand $cc ($guest + @("-DCALL_MISSING", "$PSScriptRoot/missing32.c", "absent32.a", "-lkernel32", "-o", "missing32.exe"))
    Invoke-FixtureCommand "./inspect32.exe" @("optional32.exe")
    Invoke-FixtureCommand "./inspect32.exe" @("missing32.exe")
    $dll = $flags + @("-nostdlib", "-shared", "-Wl,--entry,_entry@12")
    Invoke-FixtureCommand $cc ($dll + @("$PSScriptRoot/leaf32.c", "$PSScriptRoot/leaf32.def", "-lkernel32", "-Wl,--out-implib,leaf32.a", "-o", "leaf32.dll"))
    Invoke-FixtureCommand $cc ($dll + @("$PSScriptRoot/branch32.c", "$PSScriptRoot/branch32.def", "-lkernel32", "leaf32.a", "-o", "branch32.dll"))
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/dll32.c", "leaf32.a", "-lkernel32", "-o", "dll32.exe"))
    Invoke-FixtureCommand "./dll32.exe"
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/process32.c", "$PSScriptRoot/../src/modules32.c", "$PSScriptRoot/../src/pe32.c", "-pthread", "-o", "process32.exe"))
    Invoke-FixtureCommand "./process32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/services32.c", "-lkernel32", "-lole32", "-lwinmm", "-o", "services32.exe"))
    Invoke-FixtureCommand "./services32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/wait32.c", "-lkernel32", "-o", "wait32.exe"))
    Invoke-FixtureCommand "./wait32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/filter32.c", "-lkernel32", "-o", "filter32.exe"))
    Invoke-FixtureCommand "./filter32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/unwind32.c", "-lkernel32", "-o", "unwind32.exe"))
    Invoke-FixtureCommand "./unwind32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/access32.c", "-lkernel32", "-o", "access32.exe"))
    Invoke-FixtureCommand "./access32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/heap32.c", "-lshell32", "-lkernel32", "-o", "heap32.exe"))
    Invoke-FixtureCommand "./heap32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_HEAP", "$PSScriptRoot/heap32.c",
        "$PSScriptRoot/../src/heap32.c", "-pthread", "-o", "heap_adapter.exe"))
    Invoke-FixtureCommand "./heap_adapter.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/profile32.c", "-lkernel32", "-o", "profile32.exe"))
    Invoke-FixtureCommand "./profile32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_PROFILE", "$PSScriptRoot/profile32.c", "-pthread", "-o", "profile_adapter.exe"))
    Invoke-FixtureCommand "./profile_adapter.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/monitor32.c", "-luser32", "-lkernel32", "-o", "monitor32.exe"))
    Invoke-FixtureCommand "./monitor32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_TEST", "$PSScriptRoot/math32.c", "-o", "math32.exe"))
    Invoke-FixtureCommand "./math32.exe"
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/frames32.c", "-o", "frames32.exe"))
    Invoke-FixtureCommand "./frames32.exe"
    Invoke-FixtureCommand (Join-Path $Bin "i686-w64-mingw32-dlltool.exe") @("-d", "$PSScriptRoot/crt32.def", "-l", "msvc32.a")
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/crt32.c", "-fno-builtin", "msvc32.a", "-lkernel32", "-o", "crt32.exe"))
    Invoke-FixtureCommand "./crt32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_TEST", "$PSScriptRoot/crt32.c", "$PSScriptRoot/../src/crt32.c", "$PSScriptRoot/../src/heap32.c", "-pthread", "-o", "crt32_host.exe"))
    Invoke-FixtureCommand "./crt32_host.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/jump32.c", "-fno-builtin", "msvc32.a", "-lkernel32", "-o", "jump32.exe"))
    Invoke-FixtureCommand "./jump32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/vararg32.c", "-fno-builtin", "msvc32.a", "-lkernel32", "-o", "vararg32.exe"))
    Invoke-FixtureCommand "./vararg32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_TEST", "$PSScriptRoot/vararg32.c", "-o", "vararg_host.exe"))
    Invoke-FixtureCommand "./vararg_host.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/calendar32.c", "-lkernel32", "-o", "calendar32.exe"))
    Invoke-FixtureCommand "./calendar32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_TEST", "$PSScriptRoot/calendar32.c", "$PSScriptRoot/../src/calendar32.c", "-pthread", "-o", "calendar32_host.exe"))
    Invoke-FixtureCommand "./calendar32_host.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/runtime32.c", "-lkernel32", "-o", "runtime32.exe"))
    Invoke-FixtureCommand "./runtime32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/handles32.c", "-lkernel32", "-o", "handles32.exe"))
    Invoke-FixtureCommand "./handles32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/paths32.c", "-lkernel32", "-o", "paths32.exe"))
    Invoke-FixtureCommand "./paths32.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/common32.c", "-lcomctl32", "-lkernel32", "-o", "common32.exe"))
    Invoke-FixtureCommand "./common32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_COMMON", "$PSScriptRoot/common32.c", "-pthread", "-o", "common_adapter.exe"))
    Invoke-FixtureCommand "./common_adapter.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/registry32.c", "-ladvapi32", "-lkernel32", "-o", "registry32.exe"))
    # Run the registry guest only in the Android runner.
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_REGISTRY", "$PSScriptRoot/registry32.c", "$PSScriptRoot/../src/registry32.c", "-pthread", "-o", "registry_adapter.exe"))
    Invoke-FixtureCommand "./registry_adapter.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/basic32.c", "-lkernel32", "-o", "basic32.exe"))
    Invoke-FixtureCommand $cc ($guest + @("-DLOCAL_REFERENCE", "$PSScriptRoot/basic32.c", "-lkernel32", "-o", "basic_reference.exe"))
    Invoke-FixtureCommand "./basic_reference.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_BASIC", "$PSScriptRoot/basic32.c", "-pthread", "-o", "basic_adapter.exe"))
    Invoke-FixtureCommand "./basic_adapter.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/query32.c", "-lkernel32", "-o", "query32.exe"))
    Invoke-FixtureCommand "./query32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_QUERY", "$PSScriptRoot/query32.c", "-o", "query_adapter.exe"))
    Invoke-FixtureCommand "./query_adapter.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/startup32.c", "-lkernel32", "-o", "startup32.exe"))
    Invoke-FixtureCommand "./startup32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_STARTUP", "$PSScriptRoot/startup32.c",
        "$PSScriptRoot/../src/startup32.c", "-pthread", "-licu", "-o", "startup_adapter.exe"))
    Invoke-FixtureCommand "./startup_adapter.exe"
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/env32.c", "-lkernel32", "-o", "env32.exe"))
    Invoke-FixtureCommand "./env32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_ENV", "$PSScriptRoot/env32.c",
        "$PSScriptRoot/../src/startup32.c", "-pthread", "-licu", "-o", "env_adapter.exe"))
    Invoke-FixtureCommand "./env_adapter.exe"
    foreach ($case in @("1","2000","20000","thread")) {
        $define = if ($case -eq "thread") { "-DTHREAD_ONLY" } else { "-DROUNDS=$case" }
        Invoke-FixtureCommand $cc ($guest + @($define, "$PSScriptRoot/catch32.c", "-lkernel32", "-lntdll", "-o", "catch$case.exe"))
        Invoke-FixtureCommand "./catch$case.exe"
    }
    $ui = $guest + @("-I.", "-luser32", "-lkernel32")
    Invoke-FixtureCommand $cc ($ui + @("-DCATCH_WINDOW", "-DROUNDS=2000", "$PSScriptRoot/catch32.c", "-lntdll", "-o", "catchwnd.exe"))
    Invoke-FixtureCommand "./catchwnd.exe"
    Invoke-FixtureCommand (Join-Path (Split-Path $cc) "i686-w64-mingw32-windres.exe") @(
        "$PSScriptRoot/resources32.rc", "-O", "coff", "-o", "resources32.o")
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/reslookup32.c", "resources32.o", "-lkernel32", "-o", "reslookup32.exe"))
    Invoke-FixtureCommand "./reslookup32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_TEST", "$PSScriptRoot/reslookup32.c", "resources32.o", "-pthread", "-o", "reslookup32_host.exe"))
    Invoke-FixtureCommand "./reslookup32_host.exe"
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/window32.c", "resources32.o", "-lgdi32", "-o", "window32.exe"))
    Invoke-FixtureCommand "./window32.exe"
    Invoke-FixtureCommand $cc ($ui + @("-DTEST_ansi", "$PSScriptRoot/window32.c", "resources32.o", "-lgdi32", "-o", "ansi32.exe"))
    Invoke-FixtureCommand "./ansi32.exe"
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/gdi32.c", "resources32.o", "-lgdi32", "-o", "gdi32.exe"))
    Invoke-FixtureCommand "./gdi32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_GDI", "$PSScriptRoot/gdi32.c",
        "$PSScriptRoot/../src/gdi32.c", "resources32.o", "-pthread", "-o", "gdi_adapter.exe"))
    Invoke-FixtureCommand "./gdi_adapter.exe"
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/menu32.c", "resources32.o", "-lgdi32", "-o", "menu32.exe"))
    Invoke-FixtureCommand "./menu32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_MENU", "$PSScriptRoot/menu32.c", "resources32.o", "-lgdi32", "-o", "menu_adapter.exe"))
    Invoke-FixtureCommand "./menu_adapter.exe"
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/dialog_template32.c", "resources32.o", "-o", "dialog_template32.exe"))
    Invoke-FixtureCommand "./dialog_template32.exe"
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/modal32.c", "resources32.o", "-o", "modal32.exe"))
    Invoke-FixtureCommand "./modal32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_MODAL", "$PSScriptRoot/modal32.c", "resources32.o", "-o", "modal_adapter.exe"))
    Invoke-FixtureCommand "./modal_adapter.exe"
    Invoke-FixtureCommand $cc ($ui + @("-DVISIBLE_DIALOG", "$PSScriptRoot/modal32.c", "resources32.o", "-o", "modalui32.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/format32.c", "-o", "format32.exe"))
    Invoke-FixtureCommand "./format32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_FORMAT", "$PSScriptRoot/format32.c", "-o", "format_adapter.exe"))
    Invoke-FixtureCommand "./format_adapter.exe"
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/dde32.c", "-o", "dde32.exe"))
    Invoke-FixtureCommand "./dde32.exe"
    Invoke-FixtureCommand $cc ($flags + @("-DHOST_DDE", "$PSScriptRoot/dde32.c", "-pthread", "-o", "dde_adapter.exe"))
    Invoke-FixtureCommand "./dde_adapter.exe"
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/msgfilter32.c", "-o", "msgfilter32.exe"))
    Invoke-FixtureCommand "./msgfilter32.exe"
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/dialog32.c", "-o", "dialog32.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/fontscreen32.c", "-lgdi32", "-o", "fontscreen32.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/gdiscreen32.c", "-lgdi32", "-o", "gdiscreen32.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/directsound.c", "-ldsound", "-o", "directsound.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/directinput.c", "-ldinput8", "-ldxguid", "-o", "directinput.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/tone.c", "-lxinput1_4", "-lwinmm", "-o", "tone.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/triangle11.c", "-ld3d11", "-ldxguid", "-o", "triangle11.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/triangle9.c", "-ld3d9", "-o", "triangle9.exe"))
    Invoke-FixtureCommand $cc ($ui + @("-DTEXTURED", "$PSScriptRoot/triangle9.c", "-ld3d9", "-o", "texture9.exe"))
    Invoke-FixtureCommand $cc ($ui + @("-DPROBE_CAPS", "$PSScriptRoot/triangle9.c", "-ld3d9", "-o", "caps9.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/shader9.c", "-ld3d9", "-o", "shader9.exe"))
    Invoke-FixtureCommand $cc ($ui + @("-DCOMPRESSED", "-DTEXTURED", "$PSScriptRoot/triangle9.c", "-ld3d9", "-o", "mip9.exe"))
    Invoke-FixtureCommand $cc ($ui + @("-DINDEXED", "-DTEXTURED", "$PSScriptRoot/triangle9.c", "-ld3d9", "-o", "indexed9.exe"))
} finally {
    Pop-Location
}
