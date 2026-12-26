#ifndef AUDIO_MANAGER_H
#define AUDIO_MANAGER_H

#include <stdint.h>
#include <stdbool.h>
#include "audio_driver.h"

void audio_manager_init(void);

/* Spiller av rå PCM-buffer direkte på aktivt lydkort */
bool audio_play_pcm(const uint8_t* pcm_data,
                    uint32_t size,
                    uint32_t sample_rate,
                    uint16_t channels,
                    uint16_t bits_per_sample);

bool audio_stream_pcm(const uint8_t* pcm_data,
                      uint32_t size,
                      uint32_t sample_rate,
                      uint16_t channels,
                      uint16_t bits_per_sample);

/* Dekoder og spiller av lydfil (f.eks. WAV) fra minnebuffer eller disk via LIBAUDIO.ELF */
bool audio_play_buffer(const uint8_t* file_data, uint32_t file_size);
bool audio_play_file(const char* filepath);

void audio_stop(void);
void audio_set_volume(uint8_t left, uint8_t right);
bool audio_is_playing(void);

#endif /* AUDIO_MANAGER_H */
