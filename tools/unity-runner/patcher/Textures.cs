using System.Buffers.Binary;
using System.Runtime.CompilerServices;
using System.Text.Json;

/// <summary>
/// Rewrites a game's desktop textures (DXT1, DXT5, BC7) as ETC2, which every OpenGL ES 3 device reads. Mali GPUs don't
/// read the desktop formats, and Unity 2023's player shows such textures black (older players unpack them).
/// A 4x4 block takes as many bytes in both, so the data is rewritten where it is: no size, offset or mip level changes,
/// only m_TextureFormat. Crunched textures (28, 29) stay as they are.
/// </summary>
static class Textures
{
    // Unity's TextureFormat -> (what it becomes, bytes per 4x4 block)
    static readonly Dictionary<int, (int To, int Block)> Formats = new() { [10] = (45, 8), [12] = (47, 16), [25] = (47, 16) };
    static readonly Dictionary<int, string> Classes = new() { [28] = "Texture2D", [89] = "Cubemap" };

    public static void Run(IEnumerable<string> files)
    {
        var list = files.ToList();
        var done = new Dictionary<(string, long), (long Size, int Format)>();   // streamed ranges, shared by some textures
        for (int fi = 0; fi < list.Count; fi++)
        {
            var path = list[fi];
            Console.WriteLine($"file {fi + 1} of {list.Count}: {Path.GetFileName(path)}");
            var uf = UnityFile.Load(path);
            var todo = uf.Objects.Where(o => Classes.ContainsKey(o.ClassId)).ToList();
            var left = new SortedDictionary<int, int>();
            int changed = 0;
            for (int i = 0; i < todo.Count; i++)
            {
                if (i % 16 == 0) Console.WriteLine($"converted {i} of {todo.Count}");
                var o = todo[i];
                var layout = o.Layout ?? Gles3.StrippedLayout(uf, Classes[o.ClassId]) ?? throw new Exception($"no layout for {Classes[o.ClassId]} (Unity {uf.UnityVersion})");
                var v = TypeTree.Read(o.Data, layout);
                int format = Convert.ToInt32(v["m_TextureFormat"]);
                if (!Formats.TryGetValue(format, out var f))
                {
                    if (format is >= 24 and <= 29) left[format] = left.GetValueOrDefault(format) + 1;
                    continue;
                }
                var s = (Dictionary<string, object?>)v["m_StreamData"]!;
                var name = (string)s["path"]!;
                if (name == "")
                {
                    var d = (byte[])v["image data"]!;
                    if (d.Length % f.Block != 0) throw new Exception($"{v["m_Name"]}: {d.Length} bytes in format {format}");
                    Convert4x4(d, format);
                }
                else
                {
                    var stream = Path.Combine(Path.GetDirectoryName(path)!, Path.GetFileName(name));
                    long at = Convert.ToInt64(s["offset"]), size = Convert.ToInt64(s["size"]);
                    if (size % f.Block != 0) throw new Exception($"{v["m_Name"]}: {size} bytes in format {format}");
                    if (done.TryGetValue((stream, at), out var before))
                    {
                        if (before != (size, format)) throw new Exception($"{v["m_Name"]}: shares its data with another texture");
                    }
                    else
                    {
                        using var fs = new FileStream(stream, FileMode.Open, FileAccess.ReadWrite);
                        var d = new byte[size];
                        fs.Position = at; fs.ReadExactly(d);
                        Convert4x4(d, format);
                        fs.Position = at; fs.Write(d);
                        done[(stream, at)] = (size, format);
                    }
                }
                v["m_TextureFormat"] = f.To;
                o.Data = TypeTree.Write(v, layout);
                changed++;
            }
            if (changed > 0) File.WriteAllBytes(path, uf.Save());
            Console.WriteLine($"{Path.GetFileName(path)} : {changed} textures converted" + (left.Count > 0 ? "; left as they are: " + string.Join(", ", left.Select(x => $"{x.Value} in format {x.Key}")) : ""));
        }
    }

    public static void Convert4x4(byte[] d, int format)
    {
        int block = Formats[format].Block;
        Parallel.For(0, (d.Length / block + 1023) / 1024, chunk =>
        {
            Span<int> px = stackalloc int[64];   // r, g, b, a of 16 pixels, row by row
            for (int i = chunk * 1024, end = Math.Min(d.Length / block, i + 1024); i < end; i++)
            {
                var b = d.AsSpan(i * block, block);
                if (format == 10) { Bc.Color(b, px, true); BinaryPrimitives.WriteUInt64BigEndian(b, Etc.Color(px)); }
                else
                {
                    if (format == 12) { Bc.Color(b[8..], px, false); Bc.Alpha(b, px); } else Bc7.Decode(b, px);
                    BinaryPrimitives.WriteUInt64BigEndian(b, Etc.Alpha(px));
                    BinaryPrimitives.WriteUInt64BigEndian(b[8..], Etc.Color(px));
                }
            }
        });
    }
}

/// <summary>DXT blocks to pixels.</summary>
static class Bc
{
    public static void Color(ReadOnlySpan<byte> b, Span<int> px, bool dxt1)
    {
        int c0 = b[0] | b[1] << 8, c1 = b[2] | b[3] << 8;
        Span<int> p = stackalloc int[12];
        for (int i = 0; i < 2; i++)
        {
            int c = i == 0 ? c0 : c1, r = c >> 11, g = c >> 5 & 63, bl = c & 31;
            p[i * 3] = r << 3 | r >> 2; p[i * 3 + 1] = g << 2 | g >> 4; p[i * 3 + 2] = bl << 3 | bl >> 2;
        }
        for (int k = 0; k < 3; k++)
            if (!dxt1 || c0 > c1) { p[6 + k] = (2 * p[k] + p[3 + k]) / 3; p[9 + k] = (p[k] + 2 * p[3 + k]) / 3; }
            else { p[6 + k] = (p[k] + p[3 + k]) / 2; p[9 + k] = 0; }
        uint idx = BinaryPrimitives.ReadUInt32LittleEndian(b[4..]);
        for (int i = 0; i < 16; i++, idx >>= 2)
        {
            int s = (int)(idx & 3) * 3;
            px[i * 4] = p[s]; px[i * 4 + 1] = p[s + 1]; px[i * 4 + 2] = p[s + 2]; px[i * 4 + 3] = 255;
        }
    }

    public static void Alpha(ReadOnlySpan<byte> b, Span<int> px)
    {
        Span<int> a = stackalloc int[8];
        a[0] = b[0]; a[1] = b[1];
        if (a[0] > a[1]) for (int i = 1; i < 7; i++) a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7;
        else { for (int i = 1; i < 5; i++) a[i + 1] = ((5 - i) * a[0] + i * a[1]) / 5; a[6] = 0; a[7] = 255; }
        ulong idx = BinaryPrimitives.ReadUInt64LittleEndian(b) >> 16;
        for (int i = 0; i < 16; i++, idx >>= 3) px[i * 4 + 3] = a[(int)(idx & 7)];
    }
}

/// <summary>
/// Pixels to ETC2 blocks. Each block tries the ETC1 modes with both splits, the T and H modes (two unlike colours in a
/// block, as in pixel art) and the planar mode (gradients), and keeps the closest.
/// </summary>
static class Etc
{
    static readonly int[] Small = [2, 5, 9, 13, 18, 24, 33, 47], Large = [8, 17, 29, 42, 60, 80, 106, 183];
    static readonly int[] Distance = [3, 6, 11, 16, 23, 32, 41, 64];
    static readonly int[] AlphaTable =
    [
        -3, -6, -9, -15, 2, 5, 8, 14, -3, -7, -10, -13, 2, 6, 9, 12, -2, -5, -8, -13, 1, 4, 7, 12, -2, -4, -6, -13, 1, 3, 5, 12,
        -3, -6, -8, -12, 2, 5, 7, 11, -3, -7, -9, -11, 2, 6, 8, 10, -4, -7, -8, -11, 3, 6, 7, 10, -3, -5, -8, -11, 2, 4, 7, 10,
        -2, -6, -8, -10, 1, 5, 7, 9, -2, -5, -8, -10, 1, 4, 7, 9, -2, -4, -8, -10, 1, 3, 7, 9, -2, -5, -7, -10, 1, 4, 6, 9,
        -3, -4, -7, -10, 2, 3, 6, 9, -1, -2, -3, -10, 0, 1, 2, 9, -4, -6, -8, -9, 3, 5, 7, 8, -3, -5, -7, -9, 2, 4, 6, 8,
    ];

    [MethodImpl(MethodImplOptions.AggressiveInlining)] static int Clamp(int v) => v < 0 ? 0 : v > 255 ? 255 : v;
    static int X4(int v) => v * 17;
    static int X5(int v) => v << 3 | v >> 2;
    static int Q(int v, int max) => (v * max + 127) / 255;

    public static ulong Color(ReadOnlySpan<int> px)
    {
        int best = int.MaxValue;
        ulong bits = 0;
        // ETC1: two halves, each with a base colour and one of 8 brightness steps.
        Span<int> avg = stackalloc int[6];
        for (int flip = 0; flip < 2; flip++)
        {
            avg.Clear();
            for (int i = 0; i < 16; i++)
            {
                int h = (flip == 0 ? i & 3 : i >> 2) >> 1;
                for (int k = 0; k < 3; k++) avg[h * 3 + k] += px[i * 4 + k];
            }
            for (int k = 0; k < 6; k++) avg[k] = (avg[k] + 4) / 8;
            for (int diff = 0; diff < 2; diff++)
            {
                int max = diff == 1 ? 31 : 15;
                ulong w = (ulong)(diff << 1 | flip) << 32;
                int err = 0;
                (int R, int G, int B) first = default;
                for (int h = 0; h < 2; h++)
                {
                    int half = int.MaxValue; (int R, int G, int B) keep = default; int table = 0; uint index = 0;
                    int r0 = Q(avg[h * 3], max), g0 = Q(avg[h * 3 + 1], max), b0 = Q(avg[h * 3 + 2], max);
                    // The average, then the same a step brighter and darker: the steps aren't even at the ends.
                    for (int step = 0; step < 3; step++)
                    {
                        int s = step == 0 ? 0 : step == 1 ? 1 : -1;
                        int r = Math.Clamp(r0 + s, 0, max), g = Math.Clamp(g0 + s, 0, max), b = Math.Clamp(b0 + s, 0, max);
                        if (diff == 1 && h == 1)
                        {
                            r = Math.Clamp(r, first.R - 4, first.R + 3); g = Math.Clamp(g, first.G - 4, first.G + 3); b = Math.Clamp(b, first.B - 4, first.B + 3);
                            r = Math.Clamp(r, 0, 31); g = Math.Clamp(g, 0, 31); b = Math.Clamp(b, 0, 31);
                        }
                        int e = Half(px, flip, h, diff == 1 ? X5(r) : X4(r), diff == 1 ? X5(g) : X4(g), diff == 1 ? X5(b) : X4(b), half, out int t, out uint ix);
                        if (e < half) { half = e; keep = (r, g, b); table = t; index = ix; }
                    }
                    err += half;
                    w |= index | (ulong)table << (h == 0 ? 37 : 34);
                    if (h == 0) first = keep;
                    if (diff == 0) w |= (ulong)keep.R << (h == 0 ? 60 : 56) | (ulong)keep.G << (h == 0 ? 52 : 48) | (ulong)keep.B << (h == 0 ? 44 : 40);
                    else if (h == 0) w |= (ulong)keep.R << 59 | (ulong)keep.G << 51 | (ulong)keep.B << 43;
                    else w |= (ulong)(keep.R - first.R & 7) << 56 | (ulong)(keep.G - first.G & 7) << 48 | (ulong)(keep.B - first.B & 7) << 40;
                }
                if (err < best) { best = err; bits = w; }
            }
        }
        if (best == 0) return bits;
        Planar(px, ref best, ref bits);
        if (best > 16 * 12) Pair(px, ref best, ref bits);
        return bits;
    }

    static int Half(ReadOnlySpan<int> px, int flip, int h, int r, int g, int b, int limit, out int table, out uint index)
    {
        table = 0; index = 0;
        int best = limit;
        for (int t = 0; t < 8; t++)
        {
            int err = 0; uint ix = 0;
            for (int n = 0; n < 8 && err < best; n++)
            {
                int x = flip == 0 ? h * 2 + (n >> 2) : n & 3, y = flip == 0 ? n & 3 : h * 2 + (n >> 2);
                int i = (y * 4 + x) * 4, pr = px[i], pg = px[i + 1], pb = px[i + 2];
                int e = int.MaxValue, m = 0;
                for (int k = 0; k < 4; k++)
                {
                    int d = (k & 1) == 0 ? Small[t] : Large[t]; if (k > 1) d = -d;
                    int dr = Clamp(r + d) - pr, dg = Clamp(g + d) - pg, db = Clamp(b + d) - pb, q = dr * dr + dg * dg + db * db;
                    if (q < e) { e = q; m = k; }
                }
                err += e;
                int at = x * 4 + y;
                ix |= (uint)(m & 1) << at | (uint)(m >> 1) << at + 16;
            }
            if (err < best) { best = err; table = t; index = ix; }
        }
        return best;
    }

    // One colour that changes evenly over the block: a least-squares plane per channel.
    static void Planar(ReadOnlySpan<int> px, ref int best, ref ulong bits)
    {
        Span<int> o = stackalloc int[3]; Span<int> h = stackalloc int[3]; Span<int> v = stackalloc int[3];
        for (int k = 0; k < 3; k++)
        {
            int sum = 0, sx = 0, sy = 0;
            for (int i = 0; i < 16; i++) { int c = px[i * 4 + k]; sum += c; sx += c * (2 * (i & 3) - 3); sy += c * (2 * (i >> 2) - 3); }
            // mean + slope: the sum of (2x-3)^2 over the block is 80
            float mean = sum / 16f, gx = sx / 40f, gy = sy / 40f, at = mean - 1.5f * (gx + gy);
            int max = k == 1 ? 127 : 63;
            o[k] = Fit(at, max); h[k] = Fit(at + 4 * gx, max); v[k] = Fit(at + 4 * gy, max);
        }
        int err = 0;
        for (int k = 0; k < 3; k++)
        {
            int O = Wide(o[k], k), H = Wide(h[k], k), V = Wide(v[k], k);
            for (int i = 0; i < 16; i++) { int d = Clamp((i & 3) * (H - O) + (i >> 2) * (V - O) + 4 * O + 2 >> 2) - px[i * 4 + k]; err += d * d; }
        }
        if (err >= best) return;
        best = err;
        ulong w = 2UL << 32;
        w |= (ulong)o[0] << 57 | (ulong)(o[1] >> 6) << 56 | (ulong)(o[1] & 63) << 49 | (ulong)(o[2] >> 5) << 48 | (ulong)(o[2] >> 3 & 3) << 43 | (ulong)(o[2] & 7) << 39;
        w |= (ulong)(h[0] >> 1) << 34 | (ulong)(h[0] & 1) << 32 | (ulong)h[1] << 25 | (ulong)h[2] << 19 | (ulong)v[0] << 13 | (ulong)v[1] << 6 | (uint)v[2];
        bits = Overflow(NoOverflow(NoOverflow(w, 56), 48), 40);
    }

    static int Fit(float v, int max) => Math.Clamp((int)(v * max / 255f + 0.5f), 0, max);
    static int Wide(int v, int k) => k == 1 ? v << 1 | v >> 6 : v << 2 | v >> 4;

    // A channel's 5-bit value sits 3 bits above its signed 3-bit difference (at [at]). The decoder takes the T, H or
    // planar mode when red, green or blue leaves 0..31, so the spare bits are set to make it leave, or stay.
    static ulong Overflow(ulong w, int at)
    {
        int low = (int)(w >> at + 3 & 3), d = (int)(w >> at & 3);
        return low + d >= 4 ? w | 7UL << at + 5 : w | 1UL << at + 2;
    }

    static ulong NoOverflow(ulong w, int at)
    {
        int v = (int)(w >> at + 3 & 15), d = (int)(w >> at & 7); if (d > 3) d -= 8;
        return v + d < 0 ? w | 1UL << at + 7 : w;
    }

    // The T and H modes: two colours, 4 bits a channel, and one distance.
    static void Pair(ReadOnlySpan<int> px, ref int best, ref ulong bits)
    {
        // The two pixels furthest apart start two groups; each group's average is its colour.
        int a = 0, b = 0, far = -1;
        for (int i = 0; i < 16; i++) for (int j = i + 1; j < 16; j++) { int d = Dist(px, i, j); if (d > far) { far = d; a = i; b = j; } }
        Span<int> sum = stackalloc int[8]; sum.Clear();
        for (int i = 0; i < 16; i++) { int g = Dist(px, i, a) <= Dist(px, i, b) ? 0 : 4; for (int k = 0; k < 3; k++) sum[g + k] += px[i * 4 + k]; sum[g + 3]++; }
        Span<int> c = stackalloc int[6];
        for (int g = 0; g < 2; g++) for (int k = 0; k < 3; k++) c[g * 3 + k] = Q((sum[g * 4 + k] + sum[g * 4 + 3] / 2) / sum[g * 4 + 3], 15);
        Span<int> p = stackalloc int[12];
        for (int mode = 0; mode < 3; mode++)   // T with either colour alone, then H
            for (int t = 0; t < 8; t++)
            {
                int d = Distance[t], one = mode == 1 ? 3 : 0, two = 3 - one;
                for (int k = 0; k < 3; k++)
                {
                    int A = X4(c[one + k]), B = X4(c[two + k]);
                    if (mode < 2) { p[k] = A; p[3 + k] = Clamp(B + d); p[6 + k] = B; p[9 + k] = Clamp(B - d); }
                    else { p[k] = Clamp(A + d); p[3 + k] = Clamp(A - d); p[6 + k] = Clamp(B + d); p[9 + k] = Clamp(B - d); }
                }
                int err = 0; uint ix = 0;
                for (int i = 0; i < 16 && err < best; i++)
                {
                    int e = int.MaxValue, m = 0;
                    for (int s = 0; s < 4; s++)
                    {
                        int dr = p[s * 3] - px[i * 4], dg = p[s * 3 + 1] - px[i * 4 + 1], db = p[s * 3 + 2] - px[i * 4 + 2], q = dr * dr + dg * dg + db * db;
                        if (q < e) { e = q; m = s; }
                    }
                    err += e;
                    int at = (i & 3) * 4 + (i >> 2);
                    ix |= (uint)(m & 1) << at | (uint)(m >> 1) << at + 16;
                }
                if (err >= best) continue;
                ulong w;
                if (mode < 2)
                {
                    w = 2UL << 32 | ix | (ulong)(c[one] >> 2) << 59 | (ulong)(c[one] & 3) << 56 | (ulong)c[one + 1] << 52 | (ulong)c[one + 2] << 48 |
                        (ulong)c[two] << 44 | (ulong)c[two + 1] << 40 | (ulong)c[two + 2] << 36 | (ulong)(t >> 1) << 34 | (ulong)(t & 1) << 32;
                    w = Overflow(w, 56);
                }
                else
                {
                    // The distance's lowest bit is in the order of the colours.
                    int v1 = c[0] << 8 | c[1] << 4 | c[2], v2 = c[3] << 8 | c[4] << 4 | c[5];
                    int f = 0, s = 3;
                    if (v1 >= v2 != ((t & 1) == 1))
                    {
                        if (v1 == v2) continue;
                        (f, s) = (3, 0); ix ^= 0xFFFF0000;   // swapped colours: paint 0,1 <-> 2,3
                    }
                    w = 2UL << 32 | ix | (ulong)c[f] << 59 | (ulong)(c[f + 1] >> 1) << 56 | (ulong)(c[f + 1] & 1) << 52 | (ulong)(c[f + 2] >> 3) << 51 | (ulong)(c[f + 2] & 7) << 47 |
                        (ulong)c[s] << 43 | (ulong)c[s + 1] << 39 | (ulong)c[s + 2] << 35 | (ulong)(t >> 2) << 34 | (ulong)(t >> 1 & 1) << 32;
                    w = Overflow(NoOverflow(w, 56), 48);
                }
                best = err; bits = w;
            }
    }

    static int Dist(ReadOnlySpan<int> px, int i, int j)
    {
        int r = px[i * 4] - px[j * 4], g = px[i * 4 + 1] - px[j * 4 + 1], b = px[i * 4 + 2] - px[j * 4 + 2];
        return r * r + g * g + b * b;
    }

    public static ulong Alpha(ReadOnlySpan<int> px)
    {
        int lo = 255, hi = 0;
        for (int i = 0; i < 16; i++) { int a = px[i * 4 + 3]; lo = Math.Min(lo, a); hi = Math.Max(hi, a); }
        int best = int.MaxValue; ulong bits = 0;
        for (int t = 0; t < 16; t++)
        {
            if (lo == hi && t != 13) continue;   // table 13 has a zero
            var tab = AlphaTable.AsSpan(t * 8, 8);
            int range = tab[7] - tab[3];
            int m0 = lo == hi ? 1 : Math.Clamp((hi - lo + range / 2) / range, 1, 15);
            for (int mul = Math.Max(1, m0 - 1); mul <= Math.Min(15, m0 + 1); mul++)
            {
                int b0 = lo == hi ? lo : Math.Clamp((lo + hi - (tab[7] + tab[3]) * mul) / 2, 0, 255);
                for (int s = -1; s < 2; s++)
                {
                    int b = Math.Clamp(b0 + s * (lo == hi ? 0 : mul), 0, 255), err = 0; ulong ix = 0;
                    for (int n = 0; n < 16 && err < best; n++)
                    {
                        int a = px[((n & 3) * 4 + (n >> 2)) * 4 + 3], e = int.MaxValue, k = 0;   // column by column
                        for (int j = 0; j < 8; j++) { int d = Clamp(b + tab[j] * mul) - a; d *= d; if (d < e) { e = d; k = j; } }
                        err += e; ix = ix << 3 | (uint)k;
                    }
                    if (err >= best) continue;
                    best = err; bits = (ulong)b << 56 | (ulong)mul << 52 | (ulong)t << 48 | ix;
                    if (best == 0) return bits;
                }
            }
        }
        return bits;
    }
}

/// <summary>BC7 blocks to pixels.</summary>
static class Bc7
{
    // Per mode: subsets, partition bits, rotation bits, index selection bits, colour bits, alpha bits,
    // p bits (1: one per endpoint, 2: one per subset), index bits, second index bits.
    static readonly int[] Modes =
    [
        3, 4, 0, 0, 4, 0, 1, 3, 0,   2, 6, 0, 0, 6, 0, 2, 3, 0,   3, 6, 0, 0, 5, 0, 0, 2, 0,   2, 6, 0, 0, 7, 0, 1, 2, 0,
        1, 0, 2, 1, 5, 6, 0, 2, 3,   1, 0, 2, 0, 7, 8, 0, 2, 2,   1, 0, 0, 0, 7, 7, 1, 4, 0,   2, 6, 0, 0, 5, 5, 1, 2, 0,
    ];
    static readonly int[] W2 = [0, 21, 43, 64], W3 = [0, 9, 18, 27, 37, 46, 55, 64], W4 = [0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64];
    // The subset of each pixel, 16 a partition.
    const string Two =
        "0011001100110011" + "0001000100010001" + "0111011101110111" + "0001001100110111" +
        "0000000100010011" + "0011011101111111" + "0001001101111111" + "0000000100110111" +
        "0000000000010011" + "0011011111111111" + "0000000101111111" + "0000000000010111" +
        "0001011111111111" + "0000000011111111" + "0000111111111111" + "0000000000001111" +
        "0000100011101111" + "0111000100000000" + "0000000010001110" + "0111001100010000" +
        "0011000100000000" + "0000100011001110" + "0000000010001100" + "0111001100110001" +
        "0011000100010000" + "0000100010001100" + "0110011001100110" + "0011011001101100" +
        "0001011111101000" + "0000111111110000" + "0111000110001110" + "0011100110011100" +
        "0101010101010101" + "0000111100001111" + "0101101001011010" + "0011001111001100" +
        "0011110000111100" + "0101010110101010" + "0110100101101001" + "0101101010100101" +
        "0111001111001110" + "0001001111001000" + "0011001001001100" + "0011101111011100" +
        "0110100110010110" + "0011110011000011" + "0110011010011001" + "0000011001100000" +
        "0100111001000000" + "0010011100100000" + "0000001001110010" + "0000010011100100" +
        "0110110010010011" + "0011011011001001" + "0110001110011100" + "0011100111000110" +
        "0110110011001001" + "0110001100111001" + "0111111010000001" + "0001100011100111" +
        "0000111100110011" + "0011001111110000" + "0010001011101110" + "0100010001110111";
    const string Three =
        "0011001102212222" + "0001001122112221" + "0000200122112211" + "0222002200110111" +
        "0000000011221122" + "0011001100220022" + "0022002211111111" + "0011001122112211" +
        "0000000011112222" + "0000111111112222" + "0000111122222222" + "0012001200120012" +
        "0112011201120112" + "0122012201220122" + "0011011211221222" + "0011200122002220" +
        "0001001101121122" + "0111001120012200" + "0000112211221122" + "0022002200221111" +
        "0111011102220222" + "0001000122212221" + "0000001101220122" + "0000110022102210" +
        "0122012200110000" + "0012001211222222" + "0110122112210110" + "0000011012211221" +
        "0022110211020022" + "0110011020022222" + "0011012201220011" + "0000200022112221" +
        "0000000211221222" + "0222002200120011" + "0011001200220222" + "0120012001200120" +
        "0000111122220000" + "0120120120120120" + "0120201212010120" + "0011220011220011" +
        "0011112222000011" + "0101010122222222" + "0000000021212121" + "0022112200221122" +
        "0022001100220011" + "0220122102201221" + "0101222222220101" + "0000212121212121" +
        "0101010101012222" + "0222011102220111" + "0002111200021112" + "0000211221122112" +
        "0222011101110222" + "0002111211120002" + "0110011001102222" + "0000000021122112" +
        "0110011022222222" + "0022001100110022" + "0022112211220022" + "0000000000002112" +
        "0002000100020001" + "0222122202221222" + "0101222222222222" + "0111201122012220";
    // The pixel of each further subset whose index is a bit short (the first subset's is pixel 0).
    static readonly byte[] Anchor2 =
    [
        15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
        15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15,
    ];
    static readonly byte[] Anchor3A =
    [
        3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3, 3, 3, 8, 15, 3, 3, 6, 10, 5, 8, 8, 6, 8, 5, 15, 15,
        8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3,
    ];
    static readonly byte[] Anchor3B =
    [
        15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3, 15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8,
        15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6, 6, 8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8,
    ];

    public static void Decode(ReadOnlySpan<byte> b, Span<int> px)
    {
        var v = BinaryPrimitives.ReadUInt128LittleEndian(b);
        int at = 0;
        int Get(int n) { int r = (int)(uint)(v >> at) & (1 << n) - 1; at += n; return r; }
        int mode = 0;
        while (mode < 8 && Get(1) == 0) mode++;
        if (mode == 8) { px.Clear(); return; }
        var m = Modes.AsSpan(mode * 9, 9);
        int subsets = m[0], cb = m[4], ab = m[5];
        int part = Get(m[1]), rot = Get(m[2]), sel = Get(m[3]);
        Span<int> e = stackalloc int[24];   // subset, end, channel
        for (int k = 0; k < 4; k++)
            for (int i = 0; i < subsets * 2; i++) e[i * 4 + k] = k < 3 ? Get(cb) : ab > 0 ? Get(ab) : 255;
        if (m[6] > 0)
        {
            Span<int> p = stackalloc int[6];
            for (int i = 0; i < subsets * 2; i++) p[i] = m[6] == 1 || (i & 1) == 0 ? Get(1) : p[i - 1];
            for (int i = 0; i < subsets * 2; i++) for (int k = 0; k < (ab > 0 ? 4 : 3); k++) e[i * 4 + k] = e[i * 4 + k] << 1 | p[i];
            cb++; if (ab > 0) ab++;
        }
        for (int i = 0; i < subsets * 2; i++)
            for (int k = 0; k < (ab > 0 ? 4 : 3); k++) { int n = k < 3 ? cb : ab, x = e[i * 4 + k] << 8 - n; e[i * 4 + k] = x | x >> n; }
        int a2 = subsets == 2 ? Anchor2[part] : subsets == 3 ? Anchor3A[part] : -1, a3 = subsets == 3 ? Anchor3B[part] : -1;
        Span<int> ix = stackalloc int[16]; Span<int> iy = stackalloc int[16];
        for (int i = 0; i < 16; i++) ix[i] = Get(m[7] - (i == 0 || i == a2 || i == a3 ? 1 : 0));
        if (m[8] > 0) for (int i = 0; i < 16; i++) iy[i] = Get(m[8] - (i == 0 ? 1 : 0));
        int[] w1 = W(m[7]), w2 = m[8] > 0 ? W(m[8]) : w1;
        for (int i = 0; i < 16; i++)
        {
            int s = subsets == 1 ? 0 : (subsets == 2 ? Two : Three)[part * 16 + i] - '0';
            int first = w1[ix[i]], second = m[8] > 0 ? w2[iy[i]] : first;
            int wc = sel == 0 ? first : second, wa = sel == 0 ? second : first;
            for (int k = 0; k < 4; k++) { int w = k < 3 ? wc : wa; px[i * 4 + k] = (64 - w) * e[s * 8 + k] + w * e[s * 8 + 4 + k] + 32 >> 6; }
            if (rot > 0) (px[i * 4 + rot - 1], px[i * 4 + 3]) = (px[i * 4 + 3], px[i * 4 + rot - 1]);
        }
    }

    static int[] W(int bits) => bits == 2 ? W2 : bits == 3 ? W3 : W4;
}
