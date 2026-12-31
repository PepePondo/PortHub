using System;
using System.Collections.Generic;
using System.IO;
using UnityEngine;

namespace PortHub
{
    // Only material assignments in opted-in games call this. Never load code or change a source texture.
    public static class TexturePacks
    {
        static readonly Dictionary<string, string> files = new Dictionary<string, string>(StringComparer.Ordinal);
        static readonly Dictionary<string, Texture2D> loaded = new Dictionary<string, Texture2D>();
        static bool indexed;
        static int remainingPixels = 4 * 1024 * 1024;

        static void Index(string root)
        {
            indexed = true;
            if (!Directory.Exists(root)) return;
            var dirs = Directory.GetDirectories(root);
            Array.Sort(dirs, StringComparer.Ordinal);
            foreach (string dir in dirs)
            {
                if (Path.GetFileName(dir).StartsWith(".") || !File.Exists(Path.Combine(dir, "manifest.json"))) continue;
                foreach (string file in Directory.GetFiles(dir, "*.png"))
                {
                    if (files.Count == 512) return;
                    files[Path.GetFileNameWithoutExtension(file)] = file;
                }
            }
        }

        public static Texture Resolve(Texture original, string root)
        {
            Texture2D replacement = null;
            try
            {
                if (!indexed) Index(root);
                if (files.Count == 0 || !(original is Texture2D) || original == null) return original;
                string name = original.name;
                if (!files.TryGetValue(name, out string file)) return original;
                int w = original.width, h = original.height;
                if (loaded.TryGetValue(name, out var cached) && cached != null)
                    return cached.width == w && cached.height == h ? cached : original;
                if (w < 1 || h < 1 || w > 1024 || h > 1024 || w * h > remainingPixels) return original;
                files.Remove(name); // Don't keep retrying corrupt images on every frame.
                byte[] bytes;
                using (var reader = new BinaryReader(File.OpenRead(file)))
                {
                    long size = reader.BaseStream.Length;
                    if (size < 33 || size > 4 * 1024 * 1024) return original;
                    bytes = reader.ReadBytes((int)size);
                }
                // Recheck the actual buffer. Files in shared storage can change after import.
                if (bytes.Length < 33 || BitConverter.ToUInt64(bytes, 0) != 0x0a1a0a0d474e5089UL ||
                    BitConverter.ToUInt64(bytes, 8) != 0x524448490d000000UL ||
                    Dimension(bytes, 16) != w || Dimension(bytes, 20) != h) return original;
                replacement = new Texture2D(2, 2, TextureFormat.RGBA32, true);
                if (ImageConversion.LoadImage(replacement, bytes, true) && replacement.width == w && replacement.height == h)
                {
                    replacement.name = name;
                    replacement.filterMode = original.filterMode;
                    replacement.wrapMode = original.wrapMode;
                    remainingPixels -= w * h;
                    loaded[name] = replacement;
                    files[name] = file;
                    if (loaded.Count == 1) Debug.Log("PortHub: applied texture pack");
                    return replacement;
                }
            }
            catch (Exception) { Debug.LogWarning("PortHub: could not read texture pack"); }
            if (replacement != null) UnityEngine.Object.Destroy(replacement);
            return original;
        }

        static int Dimension(byte[] b, int i) => (b[i] << 24) | (b[i + 1] << 16) | (b[i + 2] << 8) | b[i + 3];
    }
}
