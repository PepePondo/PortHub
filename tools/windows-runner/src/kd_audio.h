// Shared output setup. WASAPI and XAudio2 own independent streams.
#pragma once
#include <stdint.h>
#include <aaudio/AAudio.h>

// fmt points at a guest WAVEFORMATEX / WAVEFORMATEXTENSIBLE.
int kd_audio_parse_format(const void *fmt, uint32_t *tag, uint32_t *channels, uint32_t *rate,
                          uint32_t *bits, uint32_t *block, uint32_t *aaformat);
AAudioStream *kd_audio_open(uint32_t rate, uint32_t channels, uint32_t aaformat);
#define KD_RENDER_ID "audio\\render"
static inline int kd_audio_render_id(const uint16_t *id)
{
    const char *p = KD_RENDER_ID;
    while (*p && *id == (uint16_t)*p) { ++p; ++id; }
    return !*p && !*id;
}

// WASAPI shared-mode ring.
int kd_audio_init(const void *fmt, uint64_t hns_buffer_duration);
uint32_t kd_audio_buffer_frames(void);
uint32_t kd_audio_padding(void);
uint8_t *kd_audio_get_buffer(uint32_t frames);
void kd_audio_release_buffer(uint32_t frames);
void kd_audio_set_event(uint64_t event_handle);
void kd_audio_start(void);
void kd_audio_stop(void);
void kd_audio_reset(void);
