using System.Text;
using System.Text.RegularExpressions;

// BlendModes composites the UI over a copy of the framebuffer in SIGNALIS. Its D3D
// program samples that copy from the top, while GLES starts at the bottom. Change
// only the background lookup, leaving the mesh UVs and the rest of the pass alone.
static class MeshGrab
{
    // HLSLcc picks different registers for different blend modes. Match the Y calculation
    // only when that same temporary supplies the very next grab texture sample.
    static readonly Regex FlippedY = new(
        @"(u_xlat\d+)\.z = \(-\1\.y\) \* 0\.5 \+ 1\.0;" +
        @"(?=\s*u_xlat\d+ = texture\((?:_GrabTexture|_BmMeshSharedGT), \1\.xz\);)");

    public static byte[] CorrectOrigin(string shader, byte[] glsl)
    {
        if (shader is not ("BlendModes/MeshDefault/Grab" or "BlendModes/MeshDefault/UnifiedGrab"))
            return glsl;
        var src = Encoding.Latin1.GetString(glsl);
        var corrected = FlippedY.Replace(src, "$1.z = $1.y * 0.5;");
        return corrected == src ? glsl : Encoding.Latin1.GetBytes(corrected);
    }
}
