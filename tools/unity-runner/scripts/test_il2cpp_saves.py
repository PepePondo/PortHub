"""Run with the Release patcher and synthetic Unity data only."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


PATCHER = Path(__file__).resolve().parents[1] / 'patcher/bin/Release/net9.0/patcher.dll'


class Il2cppSavesTest(unittest.TestCase):
    def test_save_exclusion_is_opt_in_and_scoped(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            game, player, assets = root / 'Example_Data', root / 'player', root / 'assets'
            data = assets / 'bin/Data'
            slot = Path('Save/slot01/save.json')
            for path in (game / slot, game / 'SaveIcons/icon.json', game / 'Resources/Save/data.json',
                         game / 'il2cpp_data/Metadata/global-metadata.dat', player / 'Data/unity default resources'):
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b'fixture')
            command = ['dotnet', PATCHER, 'prepare-il2cpp', game, player, assets]
            env = os.environ.copy()
            env.pop('PREP_SAVE_FOLDER', None)
            subprocess.run(command, env=env, check=True)
            self.assertTrue((data / slot).is_file())
            env['PREP_SAVE_FOLDER'] = 'save'
            subprocess.run(command, env=env, check=True)
            self.assertFalse((data / 'Save').exists())
            self.assertEqual((game / slot).read_bytes(), b'fixture')
            for kept in ('SaveIcons/icon.json', 'Resources/Save/data.json', 'Managed/Metadata/global-metadata.dat'):
                self.assertTrue((data / kept).is_file(), kept)


if __name__ == '__main__':
    unittest.main()
