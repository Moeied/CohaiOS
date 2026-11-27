#ifndef LIBAUDIO_H
#define LIBAUDIO_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define LIBAUDIO_ABI_VERSION 2

typedef struct {
    void* (*alloc)(uint64_t bytes);
    void  (*free)(void* ptr);
} libaudio_allocator_t;

typedef enum {
    LIBAUDIO_FMT_UNKNOWN = 0,
    LIBAUDIO_FMT_WAV     = 1,
    LIBAUDIO_FMT_AIFF    = 2,
    LIBAUDIO_FMT_MP3     = 3,
    LIBAUDIO_FMT_PLUGIN  = 100
} libaudio_format_t;

typedef struct {
    libaudio_format_t format;
    uint32_t          sample_rate;     /* f.eks. 8000, 22050, 44100, 48000 */
    uint16_t          channels;        /* 1 = mono, 2 = stereo */
    uint16_t          bits_per_sample; /* 8, 16, 24 */
    uint32_t          sample_count;    /* Totalt antall frames (per kanal) */
    uint32_t          data_bytes;      /* Total størrelse på pcm_data i bytes */
    uint8_t*          pcm_data;        /* Rå PCM-samples (little-endian) */
} libaudio_clip_t;

typedef struct {
    uint32_t abi_version;

    /* Detekterer om et registrert fagbibliotek kan dekode filen */
    libaudio_format_t (*detect_format)(const uint8_t* data, uint32_t size);

    /* Delegerer automatisk til riktig registrert fagbibliotek */
    libaudio_clip_t* (*decode_auto)(const uint8_t* data,
                                    uint32_t size,
                                    const libaudio_allocator_t* allocator);

    /* Konverterer og resampler et klipp dynamisk til ønsket maskinvareformat */
    libaudio_clip_t* (*convert_pcm)(const libaudio_clip_t* src,
                                    uint32_t target_rate,
                                    uint16_t target_channels,
                                    uint16_t target_bits,
                                    const libaudio_allocator_t* allocator);

    /* Flerkanals programvare-mikser (blander N samtidige klipp til 16-bit PCM) */
    libaudio_clip_t* (*mix_clips)(const libaudio_clip_t* const* clips,
                                  const uint8_t* volumes,
                                  uint32_t clip_count,
                                  uint32_t target_rate,
                                  uint16_t target_channels,
                                  const libaudio_allocator_t* allocator);

    /* Registrerer et eksternt fagbibliotek (AUD_*.ELF) hos Sjefen */
    bool (*register_codec)(const void* codec_interface,
                           const libaudio_allocator_t* allocator);

    /* Returnerer antall aktive fagbiblioteker registrert hos Sjefen */
    uint32_t (*get_codec_count)(void);

    /* Frigjør et dekodet/konvertert/mikset lydklipp */
    void (*free_clip)(libaudio_clip_t* clip, const libaudio_allocator_t* allocator);
} libaudio_interface_t;

typedef bool (*libaudio_init_fn)(libaudio_interface_t* out_api);

#endif /* LIBAUDIO_H */
