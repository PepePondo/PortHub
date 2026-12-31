// XAudio2 2.8/2.9 streaming voices. The guest owns sample memory until
// OnBufferEnd. Only the attached Box64 worker calls guest callbacks.
#include "shim.h"
#include <sys/resource.h>
#include <unistd.h>
#include "worker.h"
#include "kd_audio.h"
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>

enum {
    INVALID = 0x88960001u, DEVICE_LOST = 0x88960004u, UNSUPPORTED = 0x80004001u,
    NO_MEMORY = 0x8007000eu, EOS = 0x40, MAX_BUFFERS = 64, MAX_SOURCES = 32
};

// The SDK packs even the 64-bit pointer and counter fields on byte boundaries.
#pragma pack(push, 1)
typedef struct {
    u32 flags, bytes;
    const uint8_t *data;
    u32 begin, length, loop_begin, loop_length, loops;
    u64 context;
} xa_buffer;
typedef struct { u64 context; u32 queued; u64 samples; } xa_state;
#pragma pack(pop)
_Static_assert(sizeof(xa_buffer) == 44 && sizeof(xa_state) == 20, "Win64 XAudio2 ABI");

typedef struct engine engine;
typedef struct {
    void **vt;
    engine *owner;
    u32 flags, channels, rate, block;
    float volume, gain[2];
} voice;

typedef struct {
    voice base;
    u64 callback, played;
    xa_buffer queue[MAX_BUFFERS];
    u32 head, count, offset;
    u64 flushed[MAX_BUFFERS];
    u32 pending;
    double phase;
    float before[2]; // the last frame a resampled voice has passed
    int running, started, busy, destroying;
} source;

struct engine {
    void **vt;
    atomic_uint refs;
    pthread_mutex_t lock;
    pthread_cond_t idle;
    voice *master;
    source *voices[MAX_SOURCES];
    u64 callback;
    AAudioStream *stream;
    u32 rate; // what is mixed and played; the game sees the rate it asked for
    int running, worker, closing, lost, in_pass;
};

static void *engine_vt[13], *master_vt[20], *source_vt[29];
static pthread_once_t methods_once = PTHREAD_ONCE_INIT;
static void build_methods(void);

// The caller pins the voice (or engine callback) for the duration of a pass.
// Release the mutex around guest code, which can enqueue the next buffer.
static void notify(engine *e, u64 cb, unsigned slot, u64 arg)
{
    if (!cb) return;
    void *fn = (*(void ***)cb)[slot];
    pthread_mutex_unlock(&e->lock);
    bx_call(fn, 2, cb, arg);
    pthread_mutex_lock(&e->lock);
}

static float sample(const uint8_t *p, u32 bytes)
{
    if (bytes == 2) {
        int16_t s;
        memcpy(&s, p, sizeof s);
        return s / 32768.0f;
    }
    float s;
    memcpy(&s, p, sizeof s);
    return isfinite(s) ? s : 0;
}

static void mix(engine *e, source *s, float *out, u32 frames)
{
    s->busy = 1;
    voice *v = &s->base;
    u32 stride = v->block / v->channels;
    while (s->pending && !s->destroying) {
        u64 context = s->flushed[0];
        --s->pending;
        memmove(s->flushed, s->flushed + 1, s->pending * sizeof(u64));
        notify(e, s->callback, 4, context);
    }
    if (s->running && !s->destroying) {
        notify(e, s->callback, 0, s->count ? 0 : frames * v->block);
        for (u32 i = 0; i < frames && s->count && s->running && !s->destroying; ) {
            xa_buffer *b = &s->queue[s->head];
            if (!s->started) {
                s->started = 1;
                notify(e, s->callback, 3, b->context);
                continue; // callback can stop or flush this voice
            }
            if (s->phase < 1) {
                const uint8_t *p = b->data + (size_t)(b->begin + s->offset) * v->block;
                float now[2] = {sample(p, stride), v->channels == 1 ? 0 : sample(p + stride, stride)};
                if (v->rate != e->rate) { // between this frame and the one before it
                    float at = (float)s->phase;
                    for (int c = 0; c < 2; ++c) now[c] = s->before[c] + (now[c] - s->before[c]) * at;
                }
                float l = now[0] * v->volume * v->gain[0];
                float r = v->channels == 1 ? l : now[1] * v->volume * v->gain[1];
                if (e->master->channels == 1) out[i] += (l + r) * 0.5f;
                else { out[i*2] += l; out[i*2+1] += r; }
                ++i;
                s->phase += (double)v->rate / e->rate;
            }
            u32 consumed = (u32)s->phase;
            if (consumed > b->length - s->offset) consumed = b->length - s->offset;
            if (consumed && v->rate != e->rate) {
                const uint8_t *p = b->data + (size_t)(b->begin + s->offset + consumed - 1) * v->block;
                s->before[0] = sample(p, stride);
                if (v->channels > 1) s->before[1] = sample(p + stride, stride);
            }
            s->offset += consumed;
            s->phase -= consumed;
            s->played += consumed;
            if (s->offset == b->length) {
                u64 context = b->context;
                int end = b->flags & EOS;
                s->head = (s->head + 1) % MAX_BUFFERS;
                --s->count;
                s->started = s->offset = 0;
                if (end) { s->phase = 0; s->played = 0; }
                notify(e, s->callback, 4, context);
                if (end && !s->destroying) notify(e, s->callback, 2, 0);
            }
        }
        if (!s->destroying) notify(e, s->callback, 1, 0);
    }
    s->busy = 0;
    pthread_cond_broadcast(&e->idle);
}

static void *render(void *arg)
{
    engine *e = arg;
    pthread_mutex_lock(&e->lock);
    voice *m = e->master;
    // Windows gives this thread real-time priority. A game busy on every core would starve it.
    setpriority(PRIO_PROCESS, gettid(), -19);
    u32 frames = e->rate / 100, count = frames * m->channels;
    float output[1920 * 2]; // 10 ms at up to 192 kHz
    int wrote = 0, audible = 0;
    while (!e->closing) {
        if (!e->running) { pthread_cond_wait(&e->idle, &e->lock); continue; }
        memset(output, 0, count * sizeof(float));
        e->in_pass = 1;
        notify(e, e->callback, 0, 0);
        for (int i = 0; i < MAX_SOURCES; ++i) {
            source *s = e->voices[i];
            if (s && !s->destroying && (s->running || s->pending)) mix(e, s, output, frames);
        }
        notify(e, e->callback, 1, 0);
        e->in_pass = 0;
        pthread_cond_broadcast(&e->idle);
        int signal = 0;
        for (u32 i = 0; i < count; ++i) {
            float value = output[i] * m->volume * m->gain[i % m->channels];
            output[i] = fminf(1, fmaxf(-1, value));
            if (output[i] != 0) signal = 1;
        }
        for (u32 done = 0; done < frames && !e->closing; ) {
            pthread_mutex_unlock(&e->lock);
            int n = AAudioStream_write(e->stream, output + done * m->channels,
                                       frames - done, 100000000LL);
            pthread_mutex_lock(&e->lock);
            if (n <= 0) {
                fprintf(stderr, "[xaudio] AAudio write failed: %d\n", n);
                e->lost = 1;
                e->in_pass = 1;
                notify(e, e->callback, 2, DEVICE_LOST);
                e->in_pass = 0;
                goto finished;
            }
            done += n;
            if (!wrote) fprintf(stderr, "[xaudio] AAudio accepted %d frames\n", n);
            wrote = 1;
        }
        if (signal && !audible && !e->closing) {
            fprintf(stderr, "[xaudio] AAudio accepted first non-silent mix\n");
            audible = 1;
        }
    }
finished:
    e->worker = 0;
    pthread_cond_broadcast(&e->idle);
    pthread_mutex_unlock(&e->lock);
    return NULL;
}

// DestroyVoice and the last Release are synchronous barriers for guest memory.
static void close_master(engine *e)
{
    e->closing = 1;
    pthread_cond_broadcast(&e->idle);
    while (e->worker) pthread_cond_wait(&e->idle, &e->lock);
    if (e->stream) {
        AAudioStream_requestStop(e->stream);
        AAudioStream_close(e->stream);
        e->stream = NULL;
    }
    free(e->master);
    e->master = NULL;
}

static void destroy(voice *v)
{
    engine *e = v->owner;
    pthread_mutex_lock(&e->lock);
    if (v == e->master) {
        close_master(e);
    } else {
        source *s = (source *)v;
        s->destroying = 1;
        while (s->busy) pthread_cond_wait(&e->idle, &e->lock);
        for (int i = 0; i < MAX_SOURCES; ++i)
            if (e->voices[i] == s) e->voices[i] = NULL;
        free(s);
    }
    pthread_mutex_unlock(&e->lock);
}

static u32 add_ref(engine *e) { return ++e->refs; }
static u32 release(engine *e)
{
    u32 refs = --e->refs;
    if (refs) return refs;
    pthread_mutex_lock(&e->lock);
    close_master(e);
    for (int i = 0; i < MAX_SOURCES; ++i) free(e->voices[i]);
    pthread_mutex_unlock(&e->lock);
    pthread_mutex_destroy(&e->lock);
    pthread_cond_destroy(&e->idle);
    free(e);
    return 0;
}

static u32 query(engine *e, const void *iid, engine **out)
{
    static const u32 ids[][4] = {
        {0, 0, 0xc0, 0x46000000}, // IUnknown
        {0x2b02e3cf, 0x4ec32e0b, 0x2a1b45be, 0x0d21e73f},
        {0x60d8dac8, 0x4e8e5aa1, 0x5e2f97b5, 0x84d48328}
    };
    if (!out || !iid) return 0x80004003;
    *out = NULL;
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; ++i) {
        if (!memcmp(iid, ids[i], 16)) { add_ref(e); *out = e; return 0; }
    }
    return 0x80004002;
}

static u32 register_callback(engine *e, u64 cb)
{
    if (!cb) return INVALID;
    pthread_mutex_lock(&e->lock);
    u32 hr = e->callback ? INVALID : 0;
    if (!hr) e->callback = cb;
    pthread_mutex_unlock(&e->lock);
    return hr;
}

static void unregister_callback(engine *e, u64 cb)
{
    pthread_mutex_lock(&e->lock);
    if (e->callback == cb) {
        e->callback = 0;
        while (e->in_pass) pthread_cond_wait(&e->idle, &e->lock);
    }
    pthread_mutex_unlock(&e->lock);
}

static u32 create_master(engine *e, voice **out, u32 channels, u32 rate, u32 flags,
                         const uint16_t *device, void *effects)
{
    if (!out) return INVALID;
    *out = NULL;
    if (!channels) channels = 2;
    if (!rate) rate = 48000;
    if (channels > 2 || rate < 8000 || rate > 192000 || rate % 100 || (flags & ~0x10000u))
        return INVALID;
    if (effects || (device && *device && !kd_audio_render_id(device))) return UNSUPPORTED;
    pthread_mutex_lock(&e->lock);
    u32 hr = INVALID;
    if (e->master) goto done;
    voice *m = calloc(1, sizeof *m);
    if (!m) { hr = NO_MEMORY; goto done; }
    *m = (voice){master_vt, e, flags, channels, rate, 4 * channels, 1, {1, 1}};
    e->master = m;
    e->closing = e->lost = 0;
    // Play at the device's usual rate: a 48 kHz voice then needs no resampling, whatever rate the game picked.
    e->rate = 48000;
    e->stream = kd_audio_open(e->rate, channels, AAUDIO_FORMAT_PCM_FLOAT);
    // The low-latency default holds a few milliseconds, too little for a game that is late now and then.
    if (e->stream) AAudioStream_setBufferSizeInFrames(e->stream, e->rate * 6 / 100);
    if (!e->stream || AAudioStream_requestStart(e->stream) != AAUDIO_OK) {
        close_master(e);
        hr = DEVICE_LOST;
        goto done;
    }
    if (kd_spawn_callback(render, e)) {
        close_master(e);
        hr = NO_MEMORY;
        goto done;
    }
    e->worker = 1;
    *out = m;
    fprintf(stderr, "[xaudio] mastering voice: %u Hz, %u channels\n", rate, channels);
    hr = 0;
done:
    pthread_mutex_unlock(&e->lock);
    return hr;
}

static u32 create_source(engine *e, source **out, const void *fmt, u32 flags,
                         u32 max_ratio, u64 callback, const void *sends, const void *effects)
{
    if (!out) return INVALID;
    *out = NULL;
    if (effects || sends || (flags & ~6u)) return UNSUPPORTED;
    u32 tag, channels, rate, bits, block, format;
    if (kd_audio_parse_format(fmt, &tag, &channels, &rate, &bits, &block, &format) ||
        block != channels * (bits / 8) ||
        (format != AAUDIO_FORMAT_PCM_FLOAT && format != AAUDIO_FORMAT_PCM_I16)) return INVALID;
    float max;
    memcpy(&max, &max_ratio, sizeof max);
    if (!(max >= 1 && max <= 1024)) return INVALID;
    pthread_mutex_lock(&e->lock);
    u32 hr = INVALID;
    if (!e->master || e->closing || ((flags & 4) && rate != e->master->rate)) goto done;
    if (e->lost) { hr = DEVICE_LOST; goto done; }
    for (int i = 0; i < MAX_SOURCES; ++i) {
        if (e->voices[i]) continue;
        source *s = calloc(1, sizeof *s);
        if (!s) { hr = NO_MEMORY; break; }
        s->base = (voice){source_vt, e, flags, channels, rate, block, 1, {1, 1}};
        s->callback = callback;
        e->voices[i] = s;
        *out = s;
        fprintf(stderr, "[xaudio] source voice: %u Hz, %u channels, %u bits, callback=%d\n",
                rate, channels, bits, !!callback);
        hr = 0;
        break;
    }
done:
    pthread_mutex_unlock(&e->lock);
    return hr;
}

static u32 start_engine(engine *e)
{
    pthread_mutex_lock(&e->lock);
    e->running = 1;
    pthread_cond_broadcast(&e->idle);
    u32 hr = e->lost ? DEVICE_LOST : 0;
    pthread_mutex_unlock(&e->lock);
    return hr;
}

static void stop_engine(engine *e)
{
    pthread_mutex_lock(&e->lock);
    e->running = 0;
    while (e->in_pass) pthread_cond_wait(&e->idle, &e->lock);
    pthread_mutex_unlock(&e->lock);
}

static void performance(engine *e, u32 *data)
{
    if (!data) return;
    memset(data, 0, 64);
    pthread_mutex_lock(&e->lock);
    for (int i = 0; i < MAX_SOURCES; ++i) {
        if (!e->voices[i]) continue;
        ++data[10];
        if (e->voices[i]->running) ++data[9];
    }
    pthread_mutex_unlock(&e->lock);
}

static void details(voice *v, u32 *data)
{
    if (data) {
        data[0] = v->flags;
        data[1] = 0;
        data[2] = v->channels;
        data[3] = v->rate;
    }
}
static u32 channel_mask(voice *v, u32 *mask)
{
    if (!mask) return INVALID;
    *mask = v->channels == 1 ? 4 : 3;
    return 0;
}

// Scalar floats in the first four Win64 argument slots travel in XMM registers.
static float xmm1(void)
{
    float f;
    memcpy(&f, bx_emu_xmm(bx_current_emu()) + 16, sizeof f);
    return f;
}

static u32 set_volume(voice *v, u64 unused, u32 op)
{
    (void)unused;
    float gain = xmm1();
    if (op || !isfinite(gain) || fabsf(gain) > 16777216) return INVALID;
    pthread_mutex_lock(&v->owner->lock);
    v->volume = gain;
    pthread_mutex_unlock(&v->owner->lock);
    return 0;
}
static void get_volume(voice *v, float *gain)
{
    pthread_mutex_lock(&v->owner->lock);
    if (gain) *gain = v->volume;
    pthread_mutex_unlock(&v->owner->lock);
}
static u32 set_channels(voice *v, u32 n, const float *gains, u32 op)
{
    if (op || n != v->channels || !gains) return INVALID;
    for (u32 i = 0; i < n; ++i) if (!isfinite(gains[i])) return INVALID;
    pthread_mutex_lock(&v->owner->lock);
    memcpy(v->gain, gains, n * sizeof(float));
    pthread_mutex_unlock(&v->owner->lock);
    return 0;
}
static void get_channels(voice *v, u32 n, float *gains)
{
    pthread_mutex_lock(&v->owner->lock);
    if (n == v->channels && gains) memcpy(gains, v->gain, n * sizeof(float));
    pthread_mutex_unlock(&v->owner->lock);
}

static u32 start(source *s, u32 flags, u32 op)
{
    if (flags || op) return INVALID;
    engine *e = s->base.owner;
    pthread_mutex_lock(&e->lock);
    s->running = 1;
    u32 hr = e->lost ? DEVICE_LOST : 0;
    pthread_mutex_unlock(&e->lock);
    return hr;
}
static u32 stop(source *s, u32 flags, u32 op)
{
    if (flags || op) return INVALID;
    pthread_mutex_lock(&s->base.owner->lock);
    s->running = 0;
    pthread_mutex_unlock(&s->base.owner->lock);
    return 0;
}

static u32 submit(source *s, const xa_buffer *buf, const void *wma)
{
    if (!buf || !buf->data || !buf->bytes || buf->bytes > 0x80000000u ||
        buf->bytes % s->base.block || (buf->flags & ~EOS)) return INVALID;
    if (wma || buf->loops || buf->loop_begin || buf->loop_length) return UNSUPPORTED;
    u32 frames = buf->bytes / s->base.block;
    if (buf->begin >= frames || buf->length > frames - buf->begin) return INVALID;
    engine *e = s->base.owner;
    pthread_mutex_lock(&e->lock);
    u32 hr = e->lost ? DEVICE_LOST : INVALID;
    if (!e->lost && !s->destroying && s->count + s->pending < MAX_BUFFERS) {
        xa_buffer *b = &s->queue[(s->head + s->count++) % MAX_BUFFERS];
        *b = *buf;
        if (!b->length) b->length = frames - b->begin;
        hr = 0;
    }
    pthread_mutex_unlock(&e->lock);
    return hr;
}

static u32 flush(source *s)
{
    engine *e = s->base.owner;
    pthread_mutex_lock(&e->lock);
    u32 keep = s->running && s->started;
    // Return discarded contexts on the audio worker, never on the caller.
    if (s->callback)
        for (u32 i = keep; i < s->count; ++i)
            s->flushed[s->pending++] = s->queue[(s->head + i) % MAX_BUFFERS].context;
    s->count = keep;
    if (!keep) { s->offset = s->started = 0; s->phase = 0; }
    pthread_mutex_unlock(&e->lock);
    return 0;
}

static void state(source *s, xa_state *out, u32 flags)
{
    if (!out) return;
    pthread_mutex_lock(&s->base.owner->lock);
    out->context = s->started ? s->queue[s->head].context : 0;
    out->queued = s->count;
    out->samples = (flags & 0x100) ? 0 : s->played;
    pthread_mutex_unlock(&s->base.owner->lock);
}

static u32 discontinuity(source *s)
{
    pthread_mutex_lock(&s->base.owner->lock);
    if (s->count) s->queue[(s->head + s->count - 1) % MAX_BUFFERS].flags |= EOS;
    pthread_mutex_unlock(&s->base.owner->lock);
    return 0;
}

static u32 unsupported(void) { return UNSUPPORTED; }
static u32 no_pitch(void) { return xmm1() == 1 ? 0 : UNSUPPORTED; }
static void get_ratio(source *s, float *ratio) { (void)s; if (ratio) *ratio = 1; }
static u32 no_submix(engine *e, void **out)
{
    (void)e;
    if (out) *out = NULL;
    return UNSUPPORTED;
}

#define METHOD(fn) {"xaudio2", #fn, (void *)fn, 0}
static bx_import_t engine_methods[] = {
    METHOD(query), METHOD(add_ref), METHOD(release), METHOD(register_callback),
    METHOD(unregister_callback), METHOD(create_source), METHOD(no_submix), METHOD(create_master),
    METHOD(start_engine), METHOD(stop_engine), METHOD(unsupported), METHOD(performance),
    METHOD(unsupported)
};
static bx_import_t voice_methods[] = {
    METHOD(details), METHOD(unsupported), METHOD(unsupported), METHOD(unsupported),
    METHOD(unsupported), METHOD(unsupported), METHOD(unsupported), METHOD(unsupported),
    METHOD(unsupported), METHOD(unsupported), METHOD(unsupported), METHOD(unsupported),
    METHOD(set_volume), METHOD(get_volume), METHOD(set_channels), METHOD(get_channels),
    METHOD(unsupported), METHOD(unsupported), METHOD(destroy)
};
static bx_import_t source_methods[] = {
    METHOD(start), METHOD(stop), METHOD(submit), METHOD(flush), METHOD(discontinuity),
    METHOD(unsupported), METHOD(state), METHOD(no_pitch), METHOD(get_ratio), METHOD(unsupported)
};
static bx_import_t mask_method = METHOD(channel_mask);
#undef METHOD

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
static void build_methods(void)
{
    _Static_assert(COUNT(engine_vt) == COUNT(engine_methods), "IXAudio2");
    _Static_assert(COUNT(master_vt) == COUNT(voice_methods) + 1, "IXAudio2MasteringVoice");
    _Static_assert(COUNT(source_vt) == COUNT(voice_methods) + COUNT(source_methods), "IXAudio2SourceVoice");
    for (size_t i = 0; i < COUNT(engine_methods); ++i)
        engine_vt[i] = bx_import_bridge(&engine_methods[i]);
    for (size_t i = 0; i < COUNT(voice_methods); ++i)
        master_vt[i] = source_vt[i] = bx_import_bridge(&voice_methods[i]);
    master_vt[COUNT(voice_methods)] = bx_import_bridge(&mask_method);
    for (size_t i = 0; i < COUNT(source_methods); ++i)
        source_vt[COUNT(voice_methods) + i] = bx_import_bridge(&source_methods[i]);
}

static u32 create(engine **out, u32 flags, u32 processor)
{
    (void)processor;
    if (!out) return INVALID;
    *out = NULL;
    if (flags & ~1u) return INVALID;
    pthread_once(&methods_once, build_methods);
    engine *e = calloc(1, sizeof *e);
    if (!e) return NO_MEMORY;
    e->vt = engine_vt;
    atomic_init(&e->refs, 1);
    pthread_mutex_init(&e->lock, NULL);
    pthread_cond_init(&e->idle, NULL);
    e->running = 1;
    *out = e;
    fprintf(stderr, "[xaudio] XAudio2Create succeeded\n");
    return 0;
}

bx_import_t win_xaudio_imports[] = {
    {"XAudio2_9Redist.dll", "XAudio2Create", (void *)create, 0},
    {"XAudio2_9Redist.dll", "#1", (void *)create, 0},
    {"XAudio2_9.dll", "XAudio2Create", (void *)create, 0},
    {"XAudio2_8.dll", "XAudio2Create", (void *)create, 0},
    {0}
};
