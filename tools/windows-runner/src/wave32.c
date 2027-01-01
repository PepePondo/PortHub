// One callback-free PCM waveOut stream. Keep guest buffers queued until
// Android consumes the frames. WASAPI and the x64 runner are unchanged.
#include <aaudio/AAudio.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "wave32.h"

#define LIMIT 32
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static pthread_t worker;
static AAudioStream *stream;
static unsigned block, first, count, token;
static int closing, failed;
static wave_header32 *queue[LIMIT];

static void *play(void *unused)
{
    (void)unused;
    pthread_mutex_lock(&lock);
    while (!closing) {
        while (!closing && !count) pthread_cond_wait(&changed, &lock);
        if (closing) break;
        wave_header32 *h = queue[first];
        unsigned frames = h->length / block;
        uint8_t *data = (void *)(uintptr_t)h->data;
        pthread_mutex_unlock(&lock);
        unsigned stalls = 0;
        while (frames) {
            int n = AAudioStream_write(stream, data, frames > 1024 ? 1024 : frames, 100000000);
            if (n < 0 || (!n && ++stalls == 10)) break;
            if (n) { data += n * block; frames -= n; stalls = 0; }
        }
        int64_t target = AAudioStream_getFramesWritten(stream);
        for (int i = 0; !frames && i < 500 && AAudioStream_getFramesRead(stream) < target; i++)
            usleep(2000);
        pthread_mutex_lock(&lock);
        if (frames || target < 0 || AAudioStream_getFramesRead(stream) < target) {
            failed = 1;
            fprintf(stderr, "[i386] waveOut playback failed\n");
        }
        do {
            wave_finish(queue[first]);
            first = (first + 1) % LIMIT;
            count--;
        } while (failed && count);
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
    first = count = closing = failed = 0;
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
    else if (!strcmp(name, "waveOutClose")) {
        if (count) result = STILL_PLAYING32;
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
        else if (count == LIMIT) result = 7;
        else if (!(result = wave_accept(h, block))) {
            queue[(first + count++) % LIMIT] = h;
            pthread_cond_signal(&changed);
        }
    }
    pthread_mutex_unlock(&lock);
    return result;
}
