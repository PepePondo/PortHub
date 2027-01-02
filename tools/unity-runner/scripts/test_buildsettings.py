"""Exercise the patcher's settings command without any game files.

Run after dotnet build -c Release in patcher/.
"""
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest


PATCHER = Path(__file__).resolve().parents[1] / 'patcher/bin/Release/net9.0/patcher.dll'


def fixture(version, token, graphics_api):
    # A stripped Unity format-22 file with just one BuildSettings object.
    def string(text):
        data = text.encode()
        return struct.pack('<I', len(data)) + data + bytes(-len(data) % 4)

    obj = bytes(16) + bytes(16) + string(version)  # four empty lists and 14 aligned flags
    if token is not None:
        obj += string(token)
    obj += struct.pack('<ii', 1, graphics_api)
    header = bytearray(48)
    header.extend(version.encode() + b'\0')
    header.extend(struct.pack('<i?iiBh16xi', 13, False, 1, 141, 0, -1, 1))
    header.extend(bytes(-len(header) % 4))
    header.extend(struct.pack('<qqii', 1, 0, len(obj), 0))
    header.extend(bytes(-len(header) % 16))
    struct.pack_into('>I', header, 8, 22)
    struct.pack_into('>QQ', header, 24, len(header) + len(obj), len(header))
    return header + obj


class BuildSettingsTest(unittest.TestCase):
    def test_only_the_graphics_api_changes(self):
        for version, token in [('2022.3.4f1', None), ('2022.3.51f1', None),
                               ('2022.3f1', None), ('2022.3.52f1', ''),
                               ('2022.3.62f2', 'preserve this value')]:
            with self.subTest(version=version), tempfile.TemporaryDirectory() as folder:
                path = Path(folder) / 'globalgamemanagers'
                path.write_bytes(fixture(version, token, 2))
                subprocess.run(['dotnet', PATCHER, 'settings', path, 'BuildSettings.m_GraphicsAPIs=11'], check=True)
                self.assertEqual(path.read_bytes(), fixture(version, token, 11))


if __name__ == '__main__':
    unittest.main()
