"""Check the Android video adapter without game data or a Unity installation."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


class AndroidVideoTest(unittest.TestCase):
    def test_external_sampler_is_fragment_only(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            for name in ['Video.cs', 'UnityFile.cs', 'CommonStrings.cs']:
                shutil.copy(Path(__file__).resolve().parents[1] / 'patcher' / name, root)
            (root / 'VideoTest.csproj').write_text("""<Project Sdk="Microsoft.NET.Sdk">
                <PropertyGroup>
                    <OutputType>Exe</OutputType>
                    <TargetFramework>net9.0</TargetFramework>
                    <ImplicitUsings>enable</ImplicitUsings>
                    <Nullable>enable</Nullable>
                </PropertyGroup>
            </Project>""")
            (root / 'Test.cs').write_text(r'''
using System.Text;
using System.Buffers.Binary;
static partial class Gles3
{
    // One shader type and space between two object IDs, with 32- or 64-bit offsets.
    static void CheckInsertion(bool legacy)
    {
        var bytes = new byte[208];
        BinaryPrimitives.WriteInt32BigEndian(bytes.AsSpan(8), legacy ? 21 : 22);
        BinaryPrimitives.WriteInt32BigEndian(bytes.AsSpan(legacy ? 0 : 20), legacy ? 128 : 136);
        if (legacy) {
            BinaryPrimitives.WriteInt32BigEndian(bytes.AsSpan(4), bytes.Length);
            BinaryPrimitives.WriteInt32BigEndian(bytes.AsSpan(12), 192);
        } else {
            BinaryPrimitives.WriteInt64BigEndian(bytes.AsSpan(24), bytes.Length);
            BinaryPrimitives.WriteInt64BigEndian(bytes.AsSpan(32), 192);
        }
        using var stream = new MemoryStream(bytes);
        using var writer = new BinaryWriter(stream);
        stream.Position = legacy ? 20 : 48;
        writer.Write(Encoding.ASCII.GetBytes(legacy ? "2019.4.4f1\0" : "2022.3.0f1\0"));
        writer.Write(19);
        writer.Write(false);
        writer.Write(1);
        writer.Write(48);
        writer.Write(new byte[19]);
        writer.Write(2);
        foreach (int i in new[]{0, 1})
        {
            stream.Position = (stream.Position + 3) & ~3L;
            writer.Write(42L + 2 * i);
            if (legacy) writer.Write(8 * i);
            else writer.Write(8L * i);
            writer.Write(1);
            writer.Write(0);
            bytes[192 + 8 * i] = (byte)(42 + 2 * i);
        }
        var file = new UnityFile(bytes);
        try { file.InsertAfter(file.Objects[0], 44, [99]); throw new Exception("occupied ID"); }
        catch (InvalidDataException) { }
        file.InsertAfter(file.Objects[0], 43, [43]);
        var result = new UnityFile(file.Save());
        if (!result.Objects.Select(o => o.PathId).SequenceEqual(new long[] {42,43,44}) ||
            result.Objects.Any(o => o.ClassId != 48 || o.Data.Single() != o.PathId))
            throw new Exception("object table did not round trip");
    }

    static byte[] Mapping(long target)
    {
        using var stream = new MemoryStream();
        using var writer = new BinaryWriter(stream);
        writer.Write(2);
        foreach (var (name, id) in new[] { ("Hidden/VideoDecode", 42L), ("Hidden/VideoDecodeAndroid", target) })
        {
            writer.Write(id == 0 ? 0 : 2);
            writer.Write(id);
            writer.Write(name.Length);
            writer.Write(Encoding.ASCII.GetBytes(name));
            while (stream.Length % 4 != 0) writer.Write((byte)0);
        }
        return stream.ToArray();
    }

    static int Main()
    {
        CheckInsertion(false);
        CheckInsertion(true);
        var map = Mapping(0);
        var reference = MapVideo(map, 42);
        if (!map.SequenceEqual(Mapping(43))) return 6;
        var settings = new byte[136];
        BitConverter.GetBytes(1).CopyTo(settings, 116);
        BitConverter.GetBytes(2).CopyTo(settings, 120);
        BitConverter.GetBytes(42L).CopyTo(settings, 124);
        settings[132] = 7;
        var legacy = new byte[148];
        settings.CopyTo(legacy, 12);
        var updated = IncludeVideo(legacy, reference, 42, true);
        if (updated.Length != 160 || updated[128] != 2 || updated[156] != 7 ||
            !updated.AsSpan(144, 12).SequenceEqual(reference)) return 11;
        try { IncludeVideo(settings, reference, 44, false); return 9; }
        catch (InvalidDataException) { }
        var changedSettings = IncludeVideo(settings, reference, 42, false);
        if (changedSettings.Length != 148 || changedSettings[116] != 2 || changedSettings[144] != 7 ||
            !changedSettings.AsSpan(132, 12).SequenceEqual(reference)) return 10;
        foreach (var (source, dest) in new[] { (41, 0), (42, 84) })
        {
            var invalidMap = Mapping(dest);
            try { MapVideo(invalidMap, source); return 7; }
            catch (InvalidDataException) { }
            if (!invalidMap.SequenceEqual(Mapping(dest))) return 8;
        }
        if (VideoPass("Flip_RGBA_To_RGBA") != "RGBAExternal_To_RGBA") return 1;
        if (VideoPass("Flip_RGBASplit_To_RGBA") != "RGBASplitExternal_To_RGBA") return 2;
        if (VideoPass("YCbCr_To_RGB1") != null) return 3;
        const string vertex = "#ifdef VERTEX\n#version 300 es\nuniform highp sampler2D _MainTex;\n#endif\n";
        const string fragment = "#ifdef FRAGMENT\n#version 300 es\n";
        const string other = "uniform highp sampler2D _Other;\n";
        var code = vertex + fragment + other + "uniform highp sampler2D _MainTex;\n#endif\n";
        var changed = Encoding.UTF8.GetString(ExternalVideo(Encoding.UTF8.GetBytes(code.Replace("\n", "\r\n"))));
        if (changed != vertex + fragment + "#extension GL_OES_EGL_image_external_essl3 : require\n"
            + other + "uniform highp samplerExternalOES _MainTex;\n#endif\n") return 4;
        foreach (var invalid in new[] { vertex, vertex + fragment + other })
        {
            try { ExternalVideo(Encoding.UTF8.GetBytes(invalid)); return 5; }
            catch (InvalidDataException) { }
        }
        return 0;
    }
}
''')
            subprocess.run(['dotnet', 'run', '-c', 'Release'], cwd=root, check=True)


if __name__ == '__main__':
    unittest.main()
