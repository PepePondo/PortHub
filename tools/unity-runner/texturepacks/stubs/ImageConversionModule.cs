// Compile-time declaration only. No image decoder is shipped with the helper.
namespace UnityEngine
{
    public static class ImageConversion
    {
        public static bool LoadImage(Texture2D texture, byte[] data, bool markNonReadable) => false;
    }
}
