"""Test saving on pause with a synthetic .NET game. Build patcher in Release first."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


PATCHER = Path(__file__).resolve().parents[1] / 'patcher/bin/Release/net9.0/patcher.dll'


class PauseSavesTest(unittest.TestCase):
    def test_pause_runs_the_quit_save(self):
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
                using System;
                using System.Reflection;
                var load = new GameLoad();
                var pause = typeof(GameLoad).GetMethod("OnApplicationPause", BindingFlags.Instance | BindingFlags.NonPublic);
                pause.Invoke(load, new object[] { false });
                Console.Write(load.Saves);
                pause.Invoke(load, new object[] { true });
                Console.Write(load.Saves);
                class GameLoad { public int Saves; void OnApplicationQuit() => Saves++; }
                class Other { void OnApplicationQuit() { } }
                """)
            subprocess.run(['dotnet', 'build', '-c', 'Release', '-o', src,
                            '-p:UseSharedCompilation=false'], cwd=root, check=True)
            env = os.environ.copy()
            env['PATCH_PAUSE_SAVES'] = 'GameLoad,Missing'
            cmd = ['dotnet', PATCHER, 'patch', src, dst, 'unused']
            result = subprocess.run(cmd, env=env, check=True, capture_output=True, text=True)
            self.assertIn('no Missing in this game version', result.stdout)
            self.assertNotIn('no GameLoad', result.stdout)
            result = subprocess.run(['dotnet', 'exec', '--runtimeconfig', src / 'Game.runtimeconfig.json',
                                     dst / 'Game.dll'], cwd=root, check=True, capture_output=True, text=True)
            self.assertEqual(result.stdout, '01')

            # A component that already handles pausing must not get a second handler.
            result = subprocess.run(['dotnet', PATCHER, 'patch', dst, root, 'unused'],
                                    env=env, capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("doesn't save on quitting as expected", result.stderr)


if __name__ == '__main__':
    unittest.main()
