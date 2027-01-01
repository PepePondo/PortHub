// One callback-free PCM waveOut stream. Keep guest buffers queued until
// Android consumes the frames. WASAPI and the x64 runner are unchanged.
#include <aaudio/AAudio.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "wave32.h"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static pthread_t worker;
static AAudioStream *stream;
static unsigned block, token;
static uint32_t volume;
static int closing, failed;
static wave_queue32 queue;

static void *play(void *unused)
{
    (void)unused;
    unsigned offset = 0, stalls = 0;
    int64_t last_read = 0;
    pthread_mutex_lock(&lock);
    while (!closing) {
        while (!closing && !queue.count) pthread_cond_wait(&changed, &lock);
        if (closing) break;
        wave_header32 *h = wave_pending(&queue);
        uint32_t gain=volume;
        pthread_mutex_unlock(&lock);

        // Check completions even during partial writes of a long buffer.
        int n = 0;
        int64_t end = 0;
        if (h) {
            unsigned frames = (h->length - offset) / block;
            uint8_t *data = (void *)(uintptr_t)h->data;
            if (frames>1024) frames=1024;
            const void *source=data+offset;
            int16_t scaled[2048];
            if (gain!=UINT32_MAX) {
                wave_scale32(scaled,source,frames,block,gain);
                source=scaled;
            }
            n = AAudioStream_write(stream, source, frames, 10000000);
            if (n > 0) {
                offset += n * block;
                if (offset == h->length) end = AAudioStream_getFramesWritten(stream);
            }
        } else {
            usleep(1000);
        }
        int64_t played = AAudioStream_getFramesRead(stream);
        pthread_mutex_lock(&lock);
        if (n > 0 || played > last_read) stalls = 0;
        else ++stalls;
        last_read = played;
        if (n < 0 || played < 0 || end < 0 || stalls >= (h ? 100u : 1000u)) {
            failed = 1;
            fprintf(stderr, "[i386] waveOut playback failed\n");
        } else if (h && offset == h->length) {
            wave_submitted(&queue, end);
            offset = 0;
        }
        wave_retire(&queue, played, failed);
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

static unsigned open_stream(const uint32_t *a)
{
    if (stream) return 4;
    if (!a[0] || !a[2]) return INVALID32;
    if (a[1] && a[1] != UINT32_MAX) return 2;
    if (a[5]) return 8; // no callbacks or flags yet
    uint16_t fmt[8];
    memcpy(fmt, (void *)(uintptr_t)a[2], sizeof fmt);
    uint32_t rate = fmt[2] | ((uint32_t)fmt[3] << 16);
    if (fmt[0] != 1 || (fmt[1] != 1 && fmt[1] != 2) || fmt[7] != 16 ||
        fmt[6] != 2 * fmt[1] || rate < 8000 || rate > 192000) return 32;
    AAudioStreamBuilder *builder = NULL;
    if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK) return 1;
    AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setChannelCount(builder, fmt[1]);
    AAudioStreamBuilder_setSampleRate(builder, rate);
    int result = AAudioStreamBuilder_openStream(builder, &stream);
    AAudioStreamBuilder_delete(builder);
    if (result != AAUDIO_OK) { stream = NULL; return 1; }
    block = fmt[6];
    volume=UINT32_MAX;
    queue = (wave_queue32){0};
    closing = failed = 0;
    if (AAudioStream_requestStart(stream) != AAUDIO_OK || pthread_create(&worker, NULL, play, NULL)) {
        AAudioStream_close(stream);
        stream = NULL;
        return 1;
    }
    if (!++token) ++token;
    *(uint32_t *)(uintptr_t)a[0] = token;
    fprintf(stderr, "[i386] waveOut %u Hz %u channels\n", rate, fmt[1]);
    return 0;
}

uint32_t guest32_wave(const char *name, const uint32_t *a)
{
    pthread_mutex_lock(&lock);
    unsigned result = 0;
    if (!strcmp(name, "waveOutOpen")) result = open_stream(a);
    else if (!stream || closing || a[0] != token) result = 5;
    else if (!strcmp(name,"waveOutSetVolume")) volume=a[1];
    else if (!strcmp(name,"waveOutGetVolume")) {
        if (!a[1]) result=INVALID32;
        else memcpy((void *)(uintptr_t)a[1],&volume,sizeof volume);
    }
    else if (!strcmp(name, "waveOutClose")) {
        if (queue.count) result = STILL_PLAYING32;
        else {
            closing = 1;
            pthread_cond_signal(&changed);
            pthread_mutex_unlock(&lock);
            pthread_join(worker, NULL);
            pthread_mutex_lock(&lock);
            AAudioStream_requestStop(stream);
            result = AAudioStream_close(stream) != AAUDIO_OK || failed;
            stream = NULL;
        }
    } else {
        wave_header32 *h = (void *)(uintptr_t)a[1];
        if (!h || a[2] < sizeof *h) result = INVALID32;
        else if (h->flags & QUEUED32) result = STILL_PLAYING32;
        else if (!strcmp(name, "waveOutUnprepareHeader")) h->flags &= ~PREPARED32;
        else if (failed) result = 1;
        else if (!strcmp(name, "waveOutPrepareHeader")) h->flags |= PREPARED32;
        else if (queue.count == WAVE_LIMIT) result = 7;
        else if (!(result = wave_accept(h, block))) {
            wave_append(&queue,h);
            pthread_cond_signal(&changed);
        }
    }
    pthread_mutex_unlock(&lock);
    return result;
}
