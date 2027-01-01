#include <aaudio/AAudio.h>
#include <stdint.h>
#include <stdio.h>

extern void ds_mix(int16_t *, unsigned);
static AAudioStream *output;

static aaudio_data_callback_result_t render(AAudioStream *s, void *user, void *audio, int32_t frames)
{
    (void)s; (void)user;
    ds_mix(audio, frames);
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

// Called under the mixer guard. The callback uses trylock to avoid
// waiting on the guest, including during stream shutdown.
void ds_output_close(void)
{
    if (!output) return;
    AAudioStream_requestStop(output);
    AAudioStream_close(output);
    output = NULL;
}

int ds_output_start(void)
{
    if (output && AAudioStream_getState(output) == AAUDIO_STREAM_STATE_DISCONNECTED)
        ds_output_close();
    if (output) return 1;
    AAudioStreamBuilder *b = NULL;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return 0;
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setSampleRate(b, 48000);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setDataCallback(b, render, NULL);
    int rc = AAudioStreamBuilder_openStream(b, &output);
    AAudioStreamBuilder_delete(b);
    if (rc != AAUDIO_OK) { output = NULL; return 0; }
    if (AAudioStream_requestStart(output) != AAUDIO_OK) {
        ds_output_close();
        return 0;
    }
    fprintf(stderr, "[i386] DirectSound mixer started, 48000 Hz stereo\n");
    return 1;
}
