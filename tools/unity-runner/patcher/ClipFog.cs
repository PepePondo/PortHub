using System;
using System.Text;
using System.Text.RegularExpressions;

// Unity's D3D11 fog remaps reversed clip depth before applying one of three
// fog curves. GLES already supplies forward clip Z. Repeating that remap
// saturates the fog, even on SIGNALIS's final screen quad. HLSLcc can put
// the calculation in either stage, with scalar or packed temporaries.
static class ClipFog
{
    static readonly Regex ReversedDepth = new(
        @"\b(u_xlat\d+(?:\.x)?) = (vs_TEXCOORD\d+(?:\.w)?|u_xlat\d+\.z) / _ProjectionParams\.y;\s+" +
        @"\1 = \(-\1\) \+ 1\.0;\s+" +
        @"\1 = \1 \* _ProjectionParams\.z;\s+" +
        @"\1 = max\(\1, 0\.0\);(?=\s+[\w.]+ = \1 \* unity_FogParams\.[xyz]\b)");

    public static byte[] CorrectDepth(byte[] glsl)
    {
        if (glsl.AsSpan().IndexOf("unity_FogParams"u8) < 0) return glsl;
        var src = Encoding.Latin1.GetString(glsl);
        var corrected = ReversedDepth.Replace(src, "$1 = max($2, 0.0);");
        return corrected == src ? glsl : Encoding.Latin1.GetBytes(corrected);
    }
}
