using System.Text;
using System.Buffers.Binary;

static partial class Gles3
{
    // Eight built-in shaders precede the list in 2019.4. In 2022.3 there are seven and a video mode.
    static byte[] IncludeVideo(byte[] data, byte[] reference, long source, bool legacy)
    {
        int start = legacy ? 8 * 16 : 7 * 16 + 4;
        int count = BinaryPrimitives.ReadInt32LittleEndian(data.AsSpan(start));
        if (count < 1 || count > (data.Length - start - 4) / 12)
            throw new InvalidDataException("Invalid Unity shader list.");
        int end = checked(start + 4 + count * 12);
        bool found = false;
        for (int i = start + 4; i < end; i += 12)
            if (data.AsSpan(i, 4).SequenceEqual(reference.AsSpan(0, 4)) &&
                BinaryPrimitives.ReadInt64LittleEndian(data.AsSpan(i + 4)) == source) found = true;
        if (!found) throw new InvalidDataException("Missing included Unity decoder.");
        BinaryPrimitives.WriteInt32LittleEndian(data.AsSpan(start), count + 1);
        return [..data.AsSpan(0, end), ..reference, ..data.AsSpan(end)];
    }

    // Unity 2022 ScriptMapper starts with an array of (PPtr, aligned string).
    static byte[] MapVideo(byte[] data, long pathId)
    {
        int count = BinaryPrimitives.ReadInt32LittleEndian(data);
        int at = 4, source = -1, target = -1;
        for (int i = 0; i < count; i++)
        {
            var item = data.AsSpan(at);
            int length = BinaryPrimitives.ReadInt32LittleEndian(item[12..]);
            var name = item.Slice(16, length);
            if (name.SequenceEqual("Hidden/VideoDecode"u8) &&
                BinaryPrimitives.ReadInt64LittleEndian(item[4..]) == pathId) source = at;
            if (name.SequenceEqual("Hidden/VideoDecodeAndroid"u8)) target = at;
            at = checked(at + 16 + ((length + 3) & ~3));
        }
        if (source < 0 || target < 0 || !data.AsSpan(target, 12).SequenceEqual(new byte[12]))
            throw new InvalidDataException("Unexpected Unity video shader mapping.");
        data.AsSpan(source, 4).CopyTo(data.AsSpan(target, 4));
        BinaryPrimitives.WriteInt64LittleEndian(data.AsSpan(target + 4), checked(pathId + 1));
        return data.AsSpan(target, 12).ToArray();
    }

    // Reuse the player's translated flip and split-alpha programs. Android's
    // decoder supplies an external texture instead of a regular 2D texture.
    static string? VideoPass(string name) => name switch
    {
        "Flip_RGBA_To_RGBA" => "RGBAExternal_To_RGBA",
        "Flip_RGBASplit_To_RGBA" => "RGBASplitExternal_To_RGBA",
        _ => null
    };

    static byte[] ExternalVideo(byte[] program)
    {
        const string header = "#ifdef FRAGMENT\n#version 300 es\n";
        const string sampler = "sampler2D _MainTex;";
        var src = Encoding.UTF8.GetString(program).Replace("\r\n", "\n");
        int fragment = src.IndexOf(header, StringComparison.Ordinal);
        if (fragment < 0 || src.IndexOf(sampler, fragment, StringComparison.Ordinal) < 0)
            throw new InvalidDataException("Unsupported Unity video texture program.");
        var body = src[(fragment + header.Length)..].Replace(sampler, "samplerExternalOES _MainTex;");
        return Encoding.UTF8.GetBytes(src[..(fragment + header.Length)] +
            "#extension GL_OES_EGL_image_external_essl3 : require\n" + body);
    }
}
