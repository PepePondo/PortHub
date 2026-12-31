"""Test relative save redirection with a synthetic .NET game. Build patcher in Release first."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


PATCHER = Path(__file__).resolve().parents[1] / 'patcher/bin/Release/net9.0/patcher.dll'


class RelativeSavesTest(unittest.TestCase):
    def test_only_opted_in_save_io_changes(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            src = root / 'Managed'
            dst = root / 'patched'
            dst.mkdir()
            (root / 'Game.csproj').write_text("""
                <Project Sdk="Microsoft.NET.Sdk">
                  <PropertyGroup>
                    <TargetFramework>net9.0</TargetFramework>
                    <OutputType>Exe</OutputType>
                  </PropertyGroup>
                </Project>""")
            (root / 'Game.cs').write_text("""
                using System.IO;
                static string Label(bool plain) => plain ? "Saves" : "Saves/";
                if (!Directory.Exists("Saves")) Directory.CreateDirectory("Saves");
                File.WriteAllText("Saves/" + args[0], Label(true) + Label(false));
                """)
            subprocess.run(['dotnet', 'build', '-c', 'Release', '-o', src,
                            '-p:UseSharedCompilation=false'], cwd=root, check=True)
            env = os.environ.copy()
            env.pop('PATCH_RELATIVE_SAVES', None)
            cmd = ['dotnet', PATCHER, 'patch', src, dst, 'unused']
            subprocess.run(cmd, env=env, check=True)
            self.assertFalse((dst / 'Game.dll').exists())

            target = root / 'Shared Saves'
            env['PATCH_RELATIVE_SAVES'] = target.as_posix()
            subprocess.run(cmd, env=env, check=True)
            subprocess.run(['dotnet', 'exec', '--runtimeconfig', src / 'Game.runtimeconfig.json',
                            dst / 'Game.dll', 'slot'], cwd=root, check=True)
            self.assertFalse((root / 'Saves').exists())
            self.assertEqual((target / 'slot').read_text(), 'SavesSaves/')

            # A changed game with no recognized pattern must fail setup.
            result = subprocess.run(['dotnet', PATCHER, 'patch', dst, root, 'unused'],
                                    env=env, capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn('expected Saves folder', result.stderr)


if __name__ == '__main__':
    unittest.main()
