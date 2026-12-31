#!/bin/sh
# Pass the .NET Framework 4.7.1 reference directory and output PortHub.TexturePacks.dll.
set -eu
FW="$1"; OUT="$2"; HERE="$(cd "$(dirname "$0")" && pwd)"
CSC="$(ls -d "${DOTNET_ROOT:-$(dirname "$(command -v dotnet)")}/sdk"/*/Roslyn/bincore/csc.dll | tail -1)"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
cs() { dotnet "$CSC" -nologo -nostdlib -noconfig -target:library -optimize+ -langversion:7.3 -r:"$FW/mscorlib.dll" "$@"; }
cs -out:"$TMP/UnityEngine.CoreModule.dll" "$HERE/stubs/CoreModule.cs"
cs -out:"$TMP/UnityEngine.ImageConversionModule.dll" -r:"$TMP/UnityEngine.CoreModule.dll" "$HERE/stubs/ImageConversionModule.cs"
cs -out:"$OUT" -r:"$TMP/UnityEngine.CoreModule.dll" -r:"$TMP/UnityEngine.ImageConversionModule.dll" "$HERE/TexturePacks.cs"
