using System.Text;

/// <summary>
/// The same for a Godot 4 pack (.pck, also with the new list of files PortHub puts behind it): its DXT1, DXT5 and BC7 textures become
/// ETC2 where they are. Mali GPUs don't read the desktop formats. Godot unpacks DXT itself, to four or eight times the size, but BC7 only
/// from 4.4 on: before, such a texture is white. The textures are .ctex files, a header and then all mip levels.
/// </summary>
static class GodotTextures
{
    const uint Gdpc = 0x43504447, Gst2 = 0x32545347;
    const int Header = 52;   // of a .ctex, up to the first mip level

    // Godot's Image.Format -> (Unity's, for Textures.Convert4x4, what it becomes, bytes per 4x4 block)
    static readonly Dictionary<int, (int Unity, int To, int Block)> Formats = new() { [17] = (10, 30, 8), [19] = (12, 31, 16), [22] = (25, 31, 16) };

    public static void Run(string path)
    {
        using var f = new FileStream(path, FileMode.Open, FileAccess.ReadWrite);
        using var r = new BinaryReader(f, Encoding.UTF8);
        // PortHub's new list of files ends with its length and the magic. The pack in front of it no longer has its own magic then.
        long start = 0;
        if (r.ReadUInt32() != Gdpc)
        {
            f.Position = f.Length - 12;
            start = f.Length - 12 - r.ReadInt64();
            if (r.ReadUInt32() != Gdpc || start < 0 || start >= f.Length) throw new Exception("not a Godot pack");
        }
        f.Position = start + 4;
        uint version = r.ReadUInt32();
        f.Position = start + 20;
        uint flags = r.ReadUInt32();
        long from = r.ReadInt64();
        // Newer Godot unpacks these textures itself, so such a pack only stays as it is.
        if (version != 2 || flags != 0) { Console.WriteLine($"a pack of version {version} with flags {flags} : left as it is"); return; }
        f.Position = start + 96;
        var files = new List<(string Name, long At, long Size)>();
        for (int n = r.ReadInt32(); n > 0; n--)
        {
            var name = Encoding.UTF8.GetString(r.ReadBytes(r.ReadInt32())).TrimEnd('\0');
            long at = from + r.ReadInt64(), size = r.ReadInt64();
            f.Position += 16;
            if (r.ReadUInt32() == 0 && name.EndsWith(".ctex")) files.Add((name, at, size));
        }
        int changed = 0;
        for (int i = 0; i < files.Count; i++)
        {
            if (i % 16 == 0) Console.WriteLine($"converted {i} of {files.Count}");
            var (name, at, size) = files[i];
            if (size <= Header) continue;
            f.Position = at;
            var head = r.ReadBytes(Header);
            // The part after the header is the plain image (0), not a PNG or WebP picture.
            if (BitConverter.ToUInt32(head, 0) != Gst2 || BitConverter.ToInt32(head, 36) != 0) continue;
            if (!Formats.TryGetValue(BitConverter.ToInt32(head, 48), out var format)) continue;
            if ((size - Header) % format.Block != 0) throw new Exception($"{name}: {size} bytes");
            var data = r.ReadBytes((int)(size - Header));
            Textures.Convert4x4(data, format.Unity);
            BitConverter.TryWriteBytes(head.AsSpan(48), format.To);
            // In one go, so a stop in between hardly leaves new data under the old format.
            f.Position = at;
            f.Write([.. head, .. data]);
            changed++;
        }
        f.Flush(true);
        Console.WriteLine($"{Path.GetFileName(path)} : {changed} textures converted");
    }
}
