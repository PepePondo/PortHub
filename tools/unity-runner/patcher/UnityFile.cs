using System.Buffers.Binary;
using System.Text;
using System.Text.Json;

/// <summary>
/// A little-endian Unity serialized file (format 14–22) without type trees, as player builds write them: its objects
/// can be read, replaced (also with a different length) and the file written back.
/// </summary>
sealed class UnityFile
{
    public sealed class Obj
    {
        public long PathId;
        public int ClassId;
        public byte[] Data = [];
        internal int TableAt;   // position of the object's start/size fields in the metadata
        internal long Start;    // original position in the data
    }

    readonly byte[] head;       // header + metadata, up to the data offset
    readonly uint version;
    public readonly List<Obj> Objects = new();

    public UnityFile(byte[] d)
    {
        version = BinaryPrimitives.ReadUInt32BigEndian(d.AsSpan(8));
        if (version < 14 || version > 22) throw new Exception($"unsupported serialized file (format {version})");
        if (d[16] != 0) throw new Exception("big-endian serialized file");
        long dataOffset; int p;
        if (version >= 22) { dataOffset = BinaryPrimitives.ReadInt64BigEndian(d.AsSpan(32)); p = 48; }
        else { dataOffset = BinaryPrimitives.ReadUInt32BigEndian(d.AsSpan(12)); p = 20; }
        head = d[..(int)dataOffset];
        while (d[p] != 0) p++;
        p++;                       // version string
        p += 4;                    // target platform
        if (d[p++] != 0) throw new Exception("file has type trees: not handled (player builds strip them)");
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
        for (int i = 0; i < count; i++)
        {
            p = (p + 3) & ~3;
            var o = new Obj { PathId = BitConverter.ToInt64(d, p) };
            p += 8;
            o.TableAt = p;
            long start; if (version >= 22) { start = BitConverter.ToInt64(d, p); p += 8; } else { start = BitConverter.ToUInt32(d, p); p += 4; }
            int size = BitConverter.ToInt32(d, p); p += 4;
            int typeIndex = BitConverter.ToInt32(d, p); p += 4;
            if (version < 16) p += 4;  // class id + isDestroyed (older formats)
            o.ClassId = version >= 16 ? classOf[typeIndex] : typeIndex;
            o.Start = start;
            o.Data = d.AsSpan((int)(dataOffset + start), size).ToArray();
            Objects.Add(o);
        }
    }

    public static UnityFile Load(string path) => new(File.ReadAllBytes(path));

    /// <summary>Writes the file with the objects' current data, each object 8-byte aligned, in their original order.</summary>
    public byte[] Save()
    {
        var h = (byte[])head.Clone();
        using var data = new MemoryStream();
        foreach (var o in Objects.OrderBy(o => o.Start))
        {
            while (data.Length % 8 != 0) data.WriteByte(0);
            long start = data.Length;
            data.Write(o.Data);
            if (version >= 22) BinaryPrimitives.WriteInt64LittleEndian(h.AsSpan(o.TableAt), start);
            else BinaryPrimitives.WriteUInt32LittleEndian(h.AsSpan(o.TableAt), checked((uint)start));
            BinaryPrimitives.WriteInt32LittleEndian(h.AsSpan(o.TableAt + (version >= 22 ? 8 : 4)), o.Data.Length);
        }
        long total = h.Length + data.Length;
        if (version >= 22) BinaryPrimitives.WriteInt64BigEndian(h.AsSpan(24), total);
        else BinaryPrimitives.WriteUInt32BigEndian(h.AsSpan(4), checked((uint)total));
        var result = new byte[total];
        h.CopyTo(result, 0);
        data.ToArray().CopyTo(result, h.Length);
        return result;
    }
}

/// <summary>
/// Reads and writes object data by a type layout ([type, name, size, flags, children], as in layouts-*.json):
/// structs become Dictionary&lt;string, object?&gt;, arrays List&lt;object?&gt; (byte[] for UInt8/char arrays), strings
/// string, numbers their C# types.
/// </summary>
static class TypeTree
{
    const int Align = 0x4000;

    public static Dictionary<string, object?> Read(byte[] d, JsonElement layout)
    {
        int p = 0;
        var v = (Dictionary<string, object?>)ReadNode(d, ref p, layout)!;
        if (p != d.Length) throw new Exception($"{layout[0].GetString()}: layout read {p} of {d.Length} bytes");
        return v;
    }

    public static byte[] Write(Dictionary<string, object?> value, JsonElement layout)
    {
        using var ms = new MemoryStream();
        using var w = new BinaryWriter(ms);
        WriteNode(w, value, layout);
        return ms.ToArray();
    }

    static object? ReadNode(byte[] d, ref int p, JsonElement n)
    {
        var type = n[0].GetString()!;
        var kids = n[4];
        object? v;
        if (type == "string") { int len = BitConverter.ToInt32(d, p); v = Encoding.UTF8.GetString(d, p + 4, len); p += 4 + len; if (Aligned(kids[0])) p = (p + 3) & ~3; }
        else if (kids.GetArrayLength() == 0) v = ReadPrim(d, ref p, type, n[2].GetInt32());
        else if (kids.GetArrayLength() == 1 && kids[0][0].GetString() == "Array") v = ReadArray(d, ref p, kids[0]);
        else if (type == "Array" || type == "TypelessData") v = ReadArray(d, ref p, n);
        else
        {
            var dict = new Dictionary<string, object?>();
            foreach (var c in kids.EnumerateArray()) dict[c[1].GetString()!] = ReadNode(d, ref p, c);
            v = dict;
        }
        if (Aligned(n)) p = (p + 3) & ~3;
        return v;
    }

    static bool Aligned(JsonElement n) => (n[3].GetInt32() & Align) != 0;

    static object ReadArray(byte[] d, ref int p, JsonElement arr)
    {
        int count = BitConverter.ToInt32(d, p); p += 4;
        var elem = arr[4][1];
        var et = elem[0].GetString();
        object v;
        if ((et == "UInt8" || et == "char" || et == "SInt8") && elem[4].GetArrayLength() == 0) { v = d.AsSpan(p, count).ToArray(); p += count; }
        else
        {
            var list = new List<object?>(count);
            for (int i = 0; i < count; i++) list.Add(ReadNode(d, ref p, elem));
            v = list;
        }
        if (Aligned(arr)) p = (p + 3) & ~3;
        return v;
    }

    static object ReadPrim(byte[] d, ref int p, string type, int size)
    {
        object v = type switch
        {
            "bool" => d[p] != 0,
            "float" => BitConverter.ToSingle(d, p),
            "double" => BitConverter.ToDouble(d, p),
            "SInt8" => (sbyte)d[p],
            "UInt8" or "char" => d[p],
            "SInt16" or "short" => BitConverter.ToInt16(d, p),
            "UInt16" or "unsigned short" => BitConverter.ToUInt16(d, p),
            "int" or "SInt32" => BitConverter.ToInt32(d, p),
            "unsigned int" or "UInt32" or "Type*" => BitConverter.ToUInt32(d, p),
            "SInt64" or "long long" => BitConverter.ToInt64(d, p),
            "UInt64" or "unsigned long long" or "FileSize" => BitConverter.ToUInt64(d, p),
            _ => size switch
            {
                1 => d[p], 2 => BitConverter.ToUInt16(d, p), 4 => BitConverter.ToUInt32(d, p), 8 => BitConverter.ToUInt64(d, p),
                _ => throw new Exception($"unknown primitive {type} ({size} bytes)"),
            },
        };
        p += size;
        return v;
    }

    static void Pad(BinaryWriter w) { while (w.BaseStream.Position % 4 != 0) w.Write((byte)0); }

    static void WriteNode(BinaryWriter w, object? v, JsonElement n)
    {
        var type = n[0].GetString()!;
        var kids = n[4];
        if (type == "string")
        {
            var b = Encoding.UTF8.GetBytes((string)v!);
            w.Write(b.Length); w.Write(b);
            if (Aligned(kids[0])) Pad(w);
        }
        else if (kids.GetArrayLength() == 0) WritePrim(w, v!, type, n[2].GetInt32());
        else if (kids.GetArrayLength() == 1 && kids[0][0].GetString() == "Array") WriteArray(w, v!, kids[0]);
        else if (type == "Array" || type == "TypelessData") WriteArray(w, v!, n);
        else
        {
            var dict = (Dictionary<string, object?>)v!;
            foreach (var c in kids.EnumerateArray()) WriteNode(w, dict[c[1].GetString()!], c);
        }
        if (Aligned(n)) Pad(w);
    }

    static void WriteArray(BinaryWriter w, object v, JsonElement arr)
    {
        var elem = arr[4][1];
        if (v is byte[] b) { w.Write(b.Length); w.Write(b); }
        else
        {
            var list = (System.Collections.IList)v;
            w.Write(list.Count);
            foreach (var e in list) WriteNode(w, e, elem);
        }
        if (Aligned(arr)) Pad(w);
    }

    static void WritePrim(BinaryWriter w, object v, string type, int size)
    {
        switch (type)
        {
            case "bool": w.Write(Convert.ToBoolean(v)); return;
            case "float": w.Write(Convert.ToSingle(v)); return;
            case "double": w.Write(Convert.ToDouble(v)); return;
        }
        long x = v is ulong u ? unchecked((long)u) : Convert.ToInt64(v);
        switch (size)
        {
            case 1: w.Write(unchecked((byte)x)); break;
            case 2: w.Write(unchecked((ushort)x)); break;
            case 4: w.Write(unchecked((uint)x)); break;
            case 8: w.Write(x); break;
            default: throw new Exception($"unknown primitive {type} ({size} bytes)");
        }
    }

    /// <summary>A zero value for layout [n] (empty arrays and strings).</summary>
    public static object? Default(JsonElement n)
    {
        var type = n[0].GetString()!;
        var kids = n[4];
        if (type == "string") return "";
        if (kids.GetArrayLength() == 0) { int p = 0; return ReadPrim(new byte[8], ref p, type, n[2].GetInt32()); }
        if (kids.GetArrayLength() == 1 && kids[0][0].GetString() == "Array") return new List<object?>();
        var dict = new Dictionary<string, object?>();
        foreach (var c in kids.EnumerateArray()) dict[c[1].GetString()!] = Default(c);
        return dict;
    }

    /// <summary>The layout of the child named [name] of [n] (descending through arrays to their element).</summary>
    public static JsonElement Child(JsonElement n, string name)
    {
        foreach (var c in n[4].EnumerateArray()) if (c[1].GetString() == name) return c;
        throw new Exception($"{n[1].GetString()} has no {name}");
    }

    public static JsonElement Element(JsonElement vectorNode) => vectorNode[4][0][4][1];
}
