// Plays the engine's mix through Unity's own audio output: a silent looping 2D AudioSource whose filter
// callback (audio thread) asks the engine for the next block.
using System;
using UnityEngine;

namespace PortHub.AkPlayer
{
    public sealed class Mixer : MonoBehaviour
    {
        public static volatile bool Paused;
        static GameObject host;
        Engine engine;
        float[] buf = new float[0];
        bool failed;

        public static void Create(Engine e)
        {
            if (host != null) return;
            host = new GameObject("PortHub Audio");
            DontDestroyOnLoad(host);
            int rate = AudioSettings.outputSampleRate > 0 ? AudioSettings.outputSampleRate : 48000;
            var src = host.AddComponent<AudioSource>();
            src.clip = AudioClip.Create("porthub-silence", rate, 1, rate, false);
            src.loop = true; src.spatialBlend = 0; src.priority = 0; src.volume = 1; src.playOnAwake = false;
            src.bypassListenerEffects = true; src.bypassReverbZones = true;
            var m = host.AddComponent<Mixer>();
            m.engine = e;
            src.Play();
        }

        public static void Destroy() { if (host != null) UnityEngine.Object.Destroy(host); host = null; }

        void OnAudioFilterRead(float[] data, int channels)
        {
            var e = engine;
            if (e == null || failed || Paused) { Array.Clear(data, 0, data.Length); return; }
            int frames = data.Length / channels;
            if (buf.Length < frames * 2) buf = new float[frames * 2];
            try { e.Render(buf, frames); }
            catch (Exception ex) { failed = true; Debug.LogError("PortHub audio: render failed: " + ex); return; }
            if (channels == 2) { Array.Copy(buf, data, frames * 2); return; }
            for (int i = 0; i < frames; i++)
            {
                if (channels == 1) { data[i] = 0.5f * (buf[i * 2] + buf[i * 2 + 1]); continue; }
                int o = i * channels;
                data[o] = buf[i * 2]; data[o + 1] = buf[i * 2 + 1];
                for (int c = 2; c < channels; c++) data[o + c] = 0;
            }
        }
    }
}
