"""Exercise the Android image fallback against a minimal synthetic UI assembly."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


PATCHER = Path(__file__).resolve().parents[1] / 'patcher/bin/Release/net9.0/patcher.dll'


class PlainImagesTest(unittest.TestCase):
    def test_only_selected_effect_uses_plain_image(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            src, dst = root / 'Managed', root / 'patched'
            dst.mkdir()
            (root / 'UI.csproj').write_text("""
                <Project Sdk="Microsoft.NET.Sdk">
                  <PropertyGroup>
                    <TargetFramework>net9.0</TargetFramework>
                    <OutputType>Exe</OutputType>
                  </PropertyGroup>
                </Project>""")
            (root / 'UI.cs').write_text("""
                using UnityEngine.UI;
                namespace UnityEngine {
                    class Component {
                        public Image image = new Image();
                        public T GetComponent<T>() where T : class => image as T;
                    }
                }
                namespace UnityEngine.UI {
                    class VertexHelper {}
                    class Graphic { public object material { get; set; } = new object(); }
                    class Image : Graphic {}
                }
                class Effect : UnityEngine.Component {
                    public bool awake, modified;
                    public void Awake() { awake = true; }
                    public void ModifyMesh(VertexHelper vh) { modified = GetComponent<Image>() != null; }
                }
                class Other : UnityEngine.Component {
                    public bool modified;
                    public void Awake() {}
                    public void ModifyMesh(VertexHelper vh) { modified = GetComponent<Image>() != null; }
                }
                class Test {
                    public static int Main() {
                        var selected = new Effect();
                        selected.Awake();
                        selected.ModifyMesh(new VertexHelper());
                        if (!selected.awake || selected.modified || selected.image.material != null) return 1;
                        var missing = new Effect { image = null };
                        missing.Awake();
                        if (!missing.awake) return 2;
                        var other = new Other();
                        other.Awake();
                        other.ModifyMesh(new VertexHelper());
                        return other.modified && other.image.material != null ? 0 : 3;
                    }
                }""")
            subprocess.run(['dotnet', 'build', '-c', 'Release', '-o', src,
                            '-p:UseSharedCompilation=false'], cwd=root, check=True)
            cmd = ['dotnet', PATCHER, 'patch', src, dst, 'unused']
            env = os.environ.copy()
            env.pop('PATCH_PLAIN_IMAGES', None)
            subprocess.run(cmd, env=env, check=True)
            self.assertFalse((dst / 'UI.dll').exists())
            env['PATCH_PLAIN_IMAGES'] = 'Effect'
            subprocess.run(cmd, env=env, check=True)
            subprocess.run(['dotnet', 'exec', '--runtimeconfig', src / 'UI.runtimeconfig.json',
                            dst / 'UI.dll'], cwd=root, check=True)


if __name__ == '__main__':
    unittest.main()
