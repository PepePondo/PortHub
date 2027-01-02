// Android timing probe. Build with the NDK's aarch64-linux-android31-clang:
//   ... -std=c11 -O2 test_audio.c -laaudio -o test_audio
// Run on an idle device with a timeout, e.g. timeout 20 ./test_audio 55.
// Compare the 600-chunk underruns and final xruns on the same output route
// and buffer size. Timing varies by device. No game files or recording needed.
#include <semaphore.h>
#include <stdatomic.h>
#include "src/kd_audio.c"

static sem_t wake;
static atomic_int pending;

// Model a WASAPI auto-reset event. Multiple signals may coalesce.
void kd_shim_set_event(uint64_t handle)
{
    if (handle && !atomic_exchange(&pending, 1)) sem_post(&wake);
}

static void refill(void)
{
    uint32_t frames = kd_audio_buffer_frames() - kd_audio_padding();
    // GetBuffer clears the buffer, so the test plays silence.
    if (frames && kd_audio_get_buffer(frames)) kd_audio_release_buffer(frames);
}

static int64_t millis(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

int main(int argc, char **argv)
{
    if (argc != 2) return 2;
    char *end;
    long delay = strtol(argv[1], &end, 10);
    if (end == argv[1] || *end || delay < 0 || delay > 250) return 2;

    // WAVEFORMATEX, 44.1 kHz stereo float.
    const uint16_t fmt[] = {3, 2, 44100, 0, 352800 & 0xffff, 352800 >> 16, 8, 32, 0};
    if (sem_init(&wake, 0, 0) || kd_audio_init(fmt, 100000)) return 1;
    kd_audio_set_event(1);
    refill();
    kd_audio_start();
    int64_t start = millis(), next = 500;
    int stalls = 0;
    while (millis() - start < 12400) {
        if (sem_wait(&wake)) return 1;
        atomic_store(&pending, 0);
        if (millis() - start >= next) {
            usleep(delay * 1000);
            next += 500;
            ++stalls;
        }
        refill();
    }
    printf("producer delay %ld ms, %d injections, burst %d, xruns %d\n", delay, stalls,
           AAudioStream_getFramesPerBurst(g_stream), AAudioStream_getXRunCount(g_stream));
    kd_audio_stop();
    sem_destroy(&wake);
    return 0;
}
