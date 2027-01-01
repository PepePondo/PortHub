# Supply a fresh scratch directory outside the repository. No visible windows or audio.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out)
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
    $guest = $flags + @("-nostdlib", "-Wl,--entry,_start")
    Invoke-FixtureCommand $cc ($flags + @("$PSScriptRoot/map32.c", "$PSScriptRoot/../src/pe32.c", "-o", "map32.exe"))
    foreach ($name in "hello", "io_thread", "exception") {
        Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/$name.c", "-lkernel32", "-o", "$name.exe"))
        Invoke-FixtureCommand "./$name.exe"
        Invoke-FixtureCommand "./map32.exe" @("$name.exe")
        Write-Output "$name passed both ways"
    }
    Invoke-FixtureCommand $hostcc ($flags + @("$PSScriptRoot/shaders.c", "-ld3dcompiler_47", "-o", "shaders.exe"))
    Invoke-FixtureCommand "./shaders.exe" @("shaders.h")
    Invoke-FixtureCommand $cc ($guest + @("$PSScriptRoot/controller.c", "-lkernel32", "-lxinput1_4", "-o", "controller.exe"))
    $ui = $guest + @("-I.", "-luser32", "-lkernel32")
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/window32.c", "-o", "window32.exe"))
    Invoke-FixtureCommand "./window32.exe"
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/tone.c", "-lxinput1_4", "-lwinmm", "-o", "tone.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/triangle11.c", "-ld3d11", "-ldxguid", "-o", "triangle11.exe"))
    Invoke-FixtureCommand $cc ($ui + @("$PSScriptRoot/triangle9.c", "-ld3d9", "-o", "triangle9.exe"))
} finally {
    Pop-Location
}
