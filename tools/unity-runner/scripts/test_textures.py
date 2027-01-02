"""Run after dotnet build -c Release in patcher/. No game files needed."""
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest


PATCHER = Path(__file__).resolve().parents[1] / 'patcher/bin/Release/net9.0/patcher.dll'


def texture_file(cls, fmt, size):
    # One 4x4 texture, without a type tree or inline pixels. The stream starts
    # after a prefix so an accidental rewrite from byte zero is visible.
    faces = 6 if cls == 89 else 1
    obj = bytes(12) + struct.pack('<6i', 4, 4, size, 0, fmt, 1)
    obj += bytes(16) + struct.pack('<ii', faces, 4 if faces == 6 else 2)
    obj += bytes(40)  # texture settings, lightmap, colour space, empty platform blob and image
    obj += struct.pack('<QII', 8, size, 8) + b'tex.resS'
    if faces == 6:
        obj += bytes(4)  # empty source texture list
    header = bytearray(48)
    header.extend(b'2022.3f1\0')
    header.extend(struct.pack('<i?iiBh16xi', 13, False, 1, cls, 0, -1, 1))
    header.extend(bytes(-len(header) % 4))
    header.extend(struct.pack('<qqii', 1, 0, len(obj), 0))
    header.extend(bytes(-len(header) % 16))
    struct.pack_into('>I', header, 8, 22)
    struct.pack_into('>QQ', header, 24, len(header) + len(obj), len(header))
    return header + obj


class TexturesTest(unittest.TestCase):
    def test_stripped_unity_2022_desktop_textures(self):
        for cls, fmt, target, size in [(28, 12, 47, 16), (89, 10, 45, 48)]:
            with self.subTest(cls=cls), tempfile.TemporaryDirectory() as directory:
                assets = Path(directory) / 'sample.assets'
                stream = Path(directory) / 'tex.resS'
                assets.write_bytes(texture_file(cls, fmt, size))
                stream.write_bytes(b'previous' + bytes(range(size)) + b'next')
                subprocess.run(['dotnet', PATCHER, 'textures', assets], check=True)
                self.assertEqual(assets.read_bytes(), texture_file(cls, target, size))
                result = stream.read_bytes()
                self.assertEqual((result[:8], result[8 + size:]), (b'previous', b'next'))
                self.assertNotEqual(result[8:8 + size], bytes(range(size)))


if __name__ == '__main__':
    unittest.main()
