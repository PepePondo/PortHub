using System.Buffers.Binary;
using System.Text;
using System.Text.Json;

// The steps that used to be Python scripts (scripts/prepare.py, patch_playersettings.py, patch_buildsettings.py,
// patch_libunity.py), so PortHub can run them on the device with the rest of the patcher.
static class Prep
{
    // ------------------------------------------------------------------ prepare

    /// <summary>
    /// Lays out a Linux Unity 2017.4 game's data folder as an Android Mono player's assets/bin/Data in [outAssets].
    /// StreamingAssets is left out: the game reads its bundles from storage (PATCH_STREAMING).
    /// </summary>
    public static void Prepare(string game, string unity, string outAssets)
    {
        var data = Path.Combine(outAssets, "bin", "Data");
        if (Directory.Exists(data)) Directory.Delete(data, true);
        var skipTop = new HashSet<string>(StringComparer.Ordinal) { "Plugins", "Mono", "x86", "x86_64", "StreamingAssets" };
        int copied = 0;
        foreach (var f in Directory.EnumerateFiles(game, "*", SearchOption.AllDirectories))
        {
            var rel = Path.GetRelativePath(game, f);
            var top = rel.Split(Path.DirectorySeparatorChar, Path.AltDirectorySeparatorChar)[0];
            if (top != rel && skipTop.Contains(top)) continue;
            var name = Path.GetFileName(f);
            if (name.EndsWith(".mdb") || name == "output_log.txt") continue;
            var dst = Path.Combine(data, rel);
            Directory.CreateDirectory(Path.GetDirectoryName(dst)!);
            File.Copy(f, dst, true);
            copied++;
        }
        Console.WriteLine($"copied {copied} files");

        // Android builds of the engine assemblies replace the Linux ones.
        var am = Path.Combine(unity, "Variations", "mono", "Managed");
        int n = 0;
        foreach (var f in Directory.GetFiles(am, "*.dll"))
        {
            var dst = Path.Combine(data, "Managed", Path.GetFileName(f));
            if (File.Exists(dst)) { File.Copy(f, dst, true); n++; }
        }
        Console.WriteLine($"replaced {n} engine assemblies");

        // Mono's machine.config where the Android player looks for it.
        var mcDir = Path.Combine(data, "Managed", "mono", "2.0");
        Directory.CreateDirectory(mcDir);
        File.Copy(Path.Combine(game, "Mono", "etc", "mono", "2.0", "machine.config"), Path.Combine(mcDir, "machine.config"), true);
        // The Android player's own built-in resources: it loads them from the Data folder itself (without them it
        // can't even load its error shader and crashes); Resources/ gets the same file in place of the desktop one.
        var builtin = Path.Combine(unity, "Data", "unity default resources");
        File.Copy(builtin, Path.Combine(data, "unity default resources"), true);
        File.Copy(builtin, Path.Combine(data, "Resources", "unity default resources"), true);

        foreach (var f in new[] { "globalgamemanagers", "globalgamemanagers.assets", "level0", "resources.assets", "sharedassets0.assets",
                     Path.Combine("Resources", "unity_builtin_extra") })
            Retarget(Path.Combine(data, f), data);
    }

    /// <summary>Sets a serialized file's build target (the int after the version string) to Android (13).</summary>
    static void Retarget(string path, string root)
    {
        if (!File.Exists(path)) return;
        using var fh = new FileStream(path, FileMode.Open, FileAccess.ReadWrite);
        var h = new byte[256];
        fh.ReadExactly(h, 0, Math.Min(256, (int)fh.Length));
        var ver = BinaryPrimitives.ReadUInt32BigEndian(h.AsSpan(8));
        if (ver < 9 || ver > 21) return;
        bool little = h[16] == 0;
        int off = Array.IndexOf(h, (byte)0, 20) + 1;
        int old = little ? BinaryPrimitives.ReadInt32LittleEndian(h.AsSpan(off)) : BinaryPrimitives.ReadInt32BigEndian(h.AsSpan(off));
        if (old == 13) return;
        var b = new byte[4];
        if (little) BinaryPrimitives.WriteInt32LittleEndian(b, 13); else BinaryPrimitives.WriteInt32BigEndian(b, 13);
        fh.Position = off;
        fh.Write(b);
        Console.WriteLine($"  {Path.GetRelativePath(root, path)}: v{ver} target {old} -> 13");
    }

    // ----------------------------------------------------------------- settings

    static readonly Dictionary<string, int> ClassIds = new() { ["AudioManager"] = 11, ["PlayerSettings"] = 129, ["BuildSettings"] = 141 };

    /// <summary>
    /// Edits int and bool fields of settings objects in globalgamemanagers in place: "field=value" for PlayerSettings,
    /// "AudioManager.field=value" or "BuildSettings.field=value" for the others. Player builds strip the type
    /// layouts from the file, so the layouts of Unity 2017.4 ship with the patcher (layouts-2017.4.json, taken
    /// from UnityPy). Only top-level fields; the file's layout never changes.
    /// </summary>
    public static void Settings(string path, IEnumerable<string> edits)
    {
        var d = File.ReadAllBytes(path);
        var objects = ReadObjects(d);
        using var layouts = JsonDocument.Parse(Layouts());
        foreach (var e in edits)
        {
            var (key, value) = (e[..e.IndexOf('=')], e[(e.IndexOf('=') + 1)..]);
            var (type, field) = key.Contains('.') ? (key[..key.IndexOf('.')], key[(key.IndexOf('.') + 1)..]) : ("PlayerSettings", key);
            if (!ClassIds.TryGetValue(type, out var cls)) throw new Exception("unknown settings type " + type);
            if (!objects.TryGetValue(cls, out var obj)) throw new Exception(type + " not found in " + path);
            if (!layouts.RootElement.TryGetProperty(type, out var root)) throw new Exception("no layout for " + type);
            int pos = obj.start;
            bool found = false;
            foreach (var child in root[4].EnumerateArray())
            {
                if (child[1].GetString() == field)
                {
                    var t = child[0].GetString();
                    if (t == "bool")
                    {
                        byte nv = value == "true" ? (byte)1 : value == "false" ? (byte)0 : throw new Exception(key + ": expected true or false");
                        Console.WriteLine($"{type}.{field} {(d[pos] != 0 ? "true" : "false")} -> {value}");
                        d[pos] = nv;
                    }
                    else if (t == "int")
                    {
                        Console.WriteLine($"{type}.{field} {BitConverter.ToInt32(d, pos)} -> {value}");
                        BinaryPrimitives.WriteInt32LittleEndian(d.AsSpan(pos), int.Parse(value));
                    }
                    else throw new Exception($"{key} is a {t}: only int and bool fields can be set");
                    found = true;
                    break;
                }
                pos = Skip(d, pos, child);
            }
            if (!found) throw new Exception($"{key} not found");
            if (pos > obj.start + obj.size) throw new Exception($"{key}: layout doesn't match the file");
        }
        File.WriteAllBytes(path, d);
    }

    static string Layouts()
    {
        using var s = typeof(Prep).Assembly.GetManifestResourceStream("layouts-2017.4.json")
            ?? throw new Exception("layouts-2017.4.json missing from the patcher");
        return new StreamReader(s).ReadToEnd();
    }

    /// <summary>Returns the position after the value described by layout [node] that starts at [pos].</summary>
    static int Skip(byte[] d, int pos, JsonElement node)
    {
        var type = node[0].GetString();
        var size = node[2].GetInt32();
        var flags = node[3].GetInt32();
        var children = node[4];
        if (type == "Array")
        {
            int count = BitConverter.ToInt32(d, pos);
            pos += 4;
            var elem = children[1];
            int elemSize = elem[2].GetInt32();
            // Fixed-size elements without alignment can be skipped at once.
            if (elemSize > 0 && elem[4].GetArrayLength() == 0 && (elem[3].GetInt32() & 0x4000) == 0) pos += count * elemSize;
            else for (int i = 0; i < count; i++) pos = Skip(d, pos, elem);
        }
        else if (children.GetArrayLength() == 0) pos += size;
        else foreach (var c in children.EnumerateArray()) pos = Skip(d, pos, c);
        if ((flags & 0x4000) != 0) pos = (pos + 3) & ~3;
        return pos;
    }

    /// <summary>Object table of a little-endian serialized file, format 14–21: class id -> (absolute start, size) of its first object.</summary>
    static Dictionary<int, (int start, int size)> ReadObjects(byte[] d)
    {
        var ver = BinaryPrimitives.ReadUInt32BigEndian(d.AsSpan(8));
        var dataOffset = (int)BinaryPrimitives.ReadUInt32BigEndian(d.AsSpan(12));
        if (ver < 14 || ver > 21 || d[16] != 0) throw new Exception($"unsupported serialized file (format {ver})");
        int p = 20;
        while (d[p] != 0) p++;
        p++;                       // version string
        p += 4;                    // target platform
        bool typeTrees = d[p++] != 0;
        if (typeTrees) throw new Exception("file has type trees: not handled (player builds strip them)");
        int typeCount = BitConverter.ToInt32(d, p); p += 4;
        var classOf = new int[typeCount];
        for (int i = 0; i < typeCount; i++)
        {
            int cls = BitConverter.ToInt32(d, p); p += 4;
            p += 1;                // stripped
            p += 2;                // script type index
            if (cls == 114) p += 16; // script id
            p += 16;               // type hash
            classOf[i] = cls;
        }
        int count = BitConverter.ToInt32(d, p); p += 4;
        var result = new Dictionary<int, (int, int)>();
        for (int i = 0; i < count; i++)
        {
            p = (p + 3) & ~3;
            p += 8;                // path id
            int start = BitConverter.ToInt32(d, p), size = BitConverter.ToInt32(d, p + 4), typeIndex = BitConverter.ToInt32(d, p + 8);
            p += 12;
            if (ver < 16) p += 4;  // class id + isDestroyed (older formats)
            var cls = ver >= 16 ? classOf[typeIndex] : typeIndex;
            result.TryAdd(cls, (dataOffset + start, size));
        }
        return result;
    }

    // ----------------------------------------------------------------- libunity

    const uint NOP = 0xE320F000;

    /// <summary>
    /// One-instruction patches to Unity 2017.4.27f1's Android Mono player engine (libunity.so, armeabi-v7a, Release).
    /// The original word is checked first, so any other libunity build is refused. File offset == address here.
    /// See scripts/patch_libunity.py for what each one does.
    /// </summary>
    static readonly (int at, uint orig, uint patched, string what)[] LibunityPatches =
    {
        (0x4F9B5C, 0xE79F0002, 0xE3A00015, "Vulkan renderer"),
        (0x4F9B8C, 0xE79F0000, 0xE3A00015, "Vulkan renderer"),
        (0x4F9E90, 0xE79F0000, 0xE3A00015, "Vulkan renderer"),
        (0x4F9A68, 0xE79F5000, 0xE3A05002, "threaded rendering"),
        (0x88B1A4, 0xE59D20E8, 0xE3A0200D, "accept Linux build target"),
        (0x88BF34, 0xE59D20E8, 0xE3A0200D, "accept Linux build target"),
        (0x86B878, 0xEBF559CA, 0xE3A00001, "skip async upload fence wait"),
        (0x2DF1FC, 0xE5840198, NOP, "gamepad L1 not a keyboard key"),
        (0x2DF204, 0xE584019C, NOP, "gamepad R1 not a keyboard key"),
        (0x2DF20C, 0xE58401A0, NOP, "gamepad L2 not a keyboard key"),
        (0x2DF214, 0xE58401A4, NOP, "gamepad R2 not a keyboard key"),
        (0x2DF21C, 0xE58401B0, NOP, "gamepad Start not a keyboard key"),
        (0x2DF224, 0xE58401B4, NOP, "gamepad Select not a keyboard key"),
    };

    public static void Libunity(string src, string dst)
    {
        var d = File.ReadAllBytes(src);
        foreach (var (at, orig, patched, what) in LibunityPatches)
        {
            var cur = BinaryPrimitives.ReadUInt32LittleEndian(d.AsSpan(at));
            if (cur == patched) continue;
            if (cur != orig) throw new Exception($"0x{at:x} ({what}): found 0x{cur:x8}, expected 0x{orig:x8}: not the analysed libunity");
            BinaryPrimitives.WriteUInt32LittleEndian(d.AsSpan(at), patched);
        }
        Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(dst))!);
        File.WriteAllBytes(dst, d);
        Console.WriteLine($"patched {LibunityPatches.Length} sites -> {dst}");
    }
}
