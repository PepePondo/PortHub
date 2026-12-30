"""Exercise the GLES framebuffer origin fix with synthetic shader snippets."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class MeshGrabTest(unittest.TestCase):
    def test_only_background_uv_is_corrected(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            shutil.copy(Path(__file__).resolve().parents[1] / 'patcher' / 'MeshGrab.cs', root)
            (root / 'Test.csproj').write_text("""<Project Sdk="Microsoft.NET.Sdk">
                <PropertyGroup>
                    <OutputType>Exe</OutputType>
                    <TargetFramework>net9.0</TargetFramework>
                </PropertyGroup>
            </Project>""")
            (root / 'Test.cs').write_text(r'''
using System;
using System.Text;
foreach (var (pass, sampler) in new[] {
    ("Grab", "_GrabTexture"), ("UnifiedGrab", "_BmMeshSharedGT")
}) {
    string name = "BlendModes/MeshDefault/" + pass;
    string y = "u_xlat12.z = (-u_xlat12.y) * 0.5 + 1.0;";
    string read = $"\nu_xlat4 = texture({sampler}, u_xlat12.xz);";
    var src = Encoding.Latin1.GetBytes(y + read + y + "\0");
    var fixedBytes = MeshGrab.CorrectOrigin(name, src);
    if (Encoding.Latin1.GetString(fixedBytes) != "u_xlat12.z = u_xlat12.y * 0.5;" + read + y + "\0")
        throw new Exception("Incorrect background or unrelated UV changed");
    void Unchanged(string shader, byte[] bytes) {
        if (MeshGrab.CorrectOrigin(shader, bytes) != bytes)
            throw new Exception("Unexpected rewrite in " + shader);
    }
    Unchanged(name, fixedBytes);
    Unchanged("BlendModes/SpriteDefault/" + pass, src);
    Unchanged(name, Encoding.Latin1.GetBytes(y + read.Replace("u_xlat12", "u_xlat3")));
    Unchanged(name, Encoding.Latin1.GetBytes(y + read.Replace(sampler, "_MainTex")));
}
''')
            subprocess.run(['dotnet', 'run', '--project', str(root)], check=True)
