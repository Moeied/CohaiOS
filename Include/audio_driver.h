#ifndef AUDIO_DRIVER_H
#define AUDIO_DRIVER_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    const char* name;

    /* Spiller av rå PCM-data med dynamisk format fra lydkilden */
    void (*play_pcm)(const uint8_t* pcm_data,
                     uint32_t size,
                     uint32_t sample_rate,
                     uint16_t channels,
                     uint16_t bits_per_sample);

    void (*stream_pcm)(const uint8_t* pcm_data,
                       uint32_t size,
                       uint32_t sample_rate,
                       uint16_t channels,
                       uint16_t bits_per_sample);

    void (*stop)(void);
    void (*set_volume)(uint8_t left, uint8_t right);
    bool (*is_playing)(void);
} audio_driver_t;

void audio_driver_register(const audio_driver_t* driver);
const audio_driver_t* audio_driver_get_active(void);

#endif /* AUDIO_DRIVER_H */
