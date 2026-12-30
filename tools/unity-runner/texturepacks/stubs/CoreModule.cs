// Compile-time declarations only. The game supplies Unity's engine modules at runtime.
namespace UnityEngine
{
    public enum TextureFormat { RGBA32 = 4 }
    public enum FilterMode { }
    public enum TextureWrapMode { }
    public class Object
    {
        public string name { get; set; }
        public static bool operator ==(Object a, Object b) => ReferenceEquals(a, b);
        public static bool operator !=(Object a, Object b) => !ReferenceEquals(a, b);
        public override bool Equals(object obj) => ReferenceEquals(this, obj);
        public override int GetHashCode() => base.GetHashCode();
        public static void Destroy(Object obj) { }
    }
    public class Texture : Object
    {
        public virtual int width { get; set; }
        public virtual int height { get; set; }
        public FilterMode filterMode { get; set; }
        public TextureWrapMode wrapMode { get; set; }
    }
    public sealed class Texture2D : Texture
    {
        public Texture2D(int w, int h, TextureFormat format, bool mipChain) { width = w; height = h; }
    }
    public static class Debug
    {
        public static void Log(object message) { }
        public static void LogWarning(object message) { }
    }
}
