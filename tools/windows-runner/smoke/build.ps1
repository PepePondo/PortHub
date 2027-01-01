# Run in a Visual Studio x64 developer shell. All generated files stay in Output.
param([Parameter(Mandatory)][string]$Output, [switch]$Graphics, [switch]$Audio)
$ErrorActionPreference = 'Stop'
$work = New-Item -ItemType Directory -Force -Path $Output
Push-Location $work.FullName
try {
    $dll = 'Game/Engine/Binaries'
    $exe = 'Game/Example/Binaries/Win64'
    New-Item -ItemType Directory -Force -Path $dll, $exe | Out-Null
    # Explicit entry points, no compiler runtime startup or redistributables.
    $defines = @()
    # Exercise the PE ordinal path even when the installed SDK links by name.
    & lib.exe /nologo /machine:x64 "/def:$PSScriptRoot/xinput.def" /out:pad.lib
    if ($LASTEXITCODE) { throw 'Cannot generate XInput ordinal imports' }
    $libs = @('pad.lib', 'user32.lib')
    if ($Audio) { $defines += '/DPROBE_AUDIO' }
    if ($Graphics) {
        $defines += '/DPROBE_GRAPHICS'
        $libs += 'dxgi.lib', 'dxguid.lib', 'd3d11.lib'
    }
    foreach ($unit in 'core', 'module', 'probe') {
        & cl.exe /nologo /std:c11 /W4 /WX /wd5105 /MD /Zl /GS- /Od @defines /c "$PSScriptRoot/$unit.c"
        if ($LASTEXITCODE) { throw "Cannot compile $unit" }
    }
    $cpp = '/nologo', '/std:c++17', '/GR', '/W4', '/WX', '/MD', '/Zl', '/GS-', '/Od', '/c'
    & cl.exe @cpp /DCORE_RTTI /FoCoreTypes.obj "$PSScriptRoot/rtti.cpp"
    if ($LASTEXITCODE) { throw 'Cannot compile DLL RTTI' }
    & cl.exe @cpp /FoExeTypes.obj "$PSScriptRoot/rtti.cpp"
    if ($LASTEXITCODE) { throw 'Cannot compile EXE RTTI' }
    if ($Audio) {
        & cl.exe @cpp /Foaudio.obj "$PSScriptRoot/audio.cpp"
        if ($LASTEXITCODE) { throw 'Cannot compile XAudio2 test' }
        $libs += 'audio.obj', 'ole32.lib'
    }
    # msvcrt.lib supplies the type_info vftable and module-local root.
    $common = '/nologo', '/nodefaultlib', '/fixed:no', 'kernel32.lib', 'vcruntime.lib', 'ucrt.lib'
    & link.exe @common /dll /entry:DllMain core.obj CoreTypes.obj msvcrt.lib /implib:Core.lib "/out:$dll/Core.dll"
    if ($LASTEXITCODE) { throw 'Cannot link Core.dll' }
    & link.exe @common /dll /entry:DllMain module.obj Core.lib /implib:Module.lib "/out:$dll/Module.dll"
    if ($LASTEXITCODE) { throw 'Cannot link Module.dll' }
    & link.exe @common /subsystem:windows /entry:mainCRTStartup probe.obj ExeTypes.obj Module.lib Core.lib msvcrt.lib shell32.lib mfplat.lib @libs "/out:$exe/Probe.exe"
    if ($LASTEXITCODE) { throw 'Cannot link Probe.exe' }
} finally {
    Pop-Location
}
