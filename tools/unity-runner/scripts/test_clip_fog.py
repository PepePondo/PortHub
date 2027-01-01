"""Check the GLES clip-depth conversion without redistributing game data."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class ClipFogTest(unittest.TestCase):
    def test_only_reversed_fog_depth_is_rewritten(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            shutil.copy(Path(__file__).resolve().parents[1] / 'patcher' / 'ClipFog.cs', root)
            (root / 'Test.csproj').write_text("""<Project Sdk="Microsoft.NET.Sdk">
                <PropertyGroup>
                    <OutputType>Exe</OutputType>
                    <TargetFramework>net9.0</TargetFramework>
                </PropertyGroup>
            </Project>""")
            (root / 'Test.cs').write_text(r'''
using System;
using System.Text;
const string pos = "gl_Position = u_xlat12;";
const string depth = @"
    u_xlat3.x = u_xlat12.z / _ProjectionParams.y;
    u_xlat3.x = (-u_xlat3.x) + 1.0;
    u_xlat3.x = u_xlat3.x * _ProjectionParams.z;
    u_xlat3.x = max(u_xlat3.x, 0.0);";
foreach (var channel in "zyx") {
    string use = "\n    v = u_xlat3.x * unity_FogParams." + channel + ";\0";
    byte[] src = Encoding.Latin1.GetBytes(pos + depth + use);
    byte[] fixedBytes = ClipFog.CorrectDepth(src);
    if (Encoding.Latin1.GetString(fixedBytes) != pos + "\n    u_xlat3.x = max(u_xlat12.z, 0.0);" + use)
        throw new Exception("Fog calculation or unrelated code changed");
    if (ClipFog.CorrectDepth(fixedBytes) != fixedBytes)
        throw new Exception("Unrelated or already converted shader changed");
    foreach (string from in new[] { "vs_TEXCOORD1", "vs_TEXCOORD3.w" }) {
        var fragment = (depth + use).Replace("u_xlat12.z", from).Replace("u_xlat3.x", "u_xlat39");
        var output = Encoding.Latin1.GetString(ClipFog.CorrectDepth(Encoding.Latin1.GetBytes(fragment)));
        if (output != $"\n    u_xlat39 = max({from}, 0.0);" + use.Replace("u_xlat3.x", "u_xlat39"))
            throw new Exception("Incorrect fragment fog");
    }
    foreach (string other in new[] { pos + depth + " x = y;" + use, pos + depth.Replace("max(u_xlat3", "max(u_xlat2") + use }) {
        var input = Encoding.Latin1.GetBytes(other);
        if (ClipFog.CorrectDepth(input) != input) throw new Exception("Unrelated depth changed");
    }
}
''', newline='\n')
            subprocess.run(['dotnet', 'run', '--project', str(root)], check=True)
