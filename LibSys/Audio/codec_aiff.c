#include "libaudio_codec.h"

static uint16_t read_be16(const uint8_t* p) {
    return ((uint16_t)(*p) << 8) | (uint16_t)(*(p + 1));
}

static uint32_t read_be32(const uint8_t* p) {
    return ((uint32_t)(*p) << 24) |
           ((uint32_t)(*(p + 1)) << 16) |
           ((uint32_t)(*(p + 2)) << 8) |
           (uint32_t)(*(p + 3));
}

/* Konverterer 80-bit IEEE 754 extended float (AIFF samplingsfrekvens) til heltall Hz */
static uint32_t parse_ieee80_rate(const uint8_t* p) {
    uint16_t exp_raw = read_be16(p) & 0x7FFFU;
    uint32_t mantissa_hi = read_be32(p + 2);
    if (exp_raw == 0 || mantissa_hi == 0) return 0;

    int32_t shift = 16383 + 31 - (int32_t)exp_raw;
    if (shift < 0 || shift >= 32) return 44100;
    return mantissa_hi >> shift;
}

static bool aiff_can_decode(const uint8_t* data, uint32_t size) {
    if (!data || size < 12) return false;
    if (read_be32(data) != 0x464F524DU) return false; /* "FORM" */
    uint32_t form_type = read_be32(data + 8);
    return (form_type == 0x41494646U || form_type == 0x41494643U); /* "AIFF" / "AIFC" */
}

static libaudio_clip_t* aiff_decode(const uint8_t* data, uint32_t size, const libaudio_allocator_t* allocator) {
    if (!aiff_can_decode(data, size) || !allocator || !allocator->alloc || !allocator->free) return NULL;

    bool has_comm = false;
    uint16_t channels = 0;
    uint32_t num_frames = 0;
    uint16_t sample_size = 0;
    uint32_t sample_rate = 0;
    const uint8_t* ssnd_data = NULL;
    uint32_t ssnd_bytes = 0;

    uint32_t pos = 12;
    while (pos + 8 <= size) {
        uint32_t chunk_id   = read_be32(data + pos);
        uint32_t chunk_size = read_be32(data + pos + 4);
        if (pos + 8 + chunk_size > size) break;

        const uint8_t* body = data + pos + 8;
        if (chunk_id == 0x434F4D4DU) { /* "COMM" */
            if (chunk_size < 18) return NULL;
            channels    = read_be16(body);
            num_frames  = read_be32(body + 2);
            sample_size = read_be16(body + 6);
            sample_rate = parse_ieee80_rate(body + 8);
            has_comm    = true;
        } else if (chunk_id == 0x53534E44U) { /* "SSND" */
            if (chunk_size < 8) return NULL;
            uint32_t offset = read_be32(body);
            if (8 + offset <= chunk_size) {
                ssnd_data  = body + 8 + offset;
                ssnd_bytes = chunk_size - 8 - offset;
            }
        }

        uint32_t step = 8 + chunk_size + (chunk_size & 1U);
        if (step < 8) break;
        pos += step;
    }

    if (!has_comm || !ssnd_data || channels == 0 || channels > 2 || sample_rate == 0) return NULL;
    if (sample_size != 8 && sample_size != 16) return NULL;

    uint32_t bytes_per_sample = sample_size / 8U;
    uint32_t expected_bytes = num_frames * channels * bytes_per_sample;
    if (expected_bytes > ssnd_bytes) expected_bytes = ssnd_bytes;
    uint32_t total_samples = expected_bytes / bytes_per_sample;

    libaudio_clip_t* clip = (libaudio_clip_t*)allocator->alloc(sizeof(libaudio_clip_t));
    uint8_t* out_pcm = (uint8_t*)allocator->alloc(expected_bytes);
    if (!clip || !out_pcm) {
        if (out_pcm) allocator->free(out_pcm);
        if (clip)    allocator->free(clip);
        return NULL;
    }

    /* Konverter Big-Endian AIFF til Little-Endian PCM */
    if (sample_size == 8) {
        /* AIFF 8-bit er signed (-128..127), konverter til unsigned (0..255) */
        for (uint32_t i = 0; i < total_samples; i++) {
            *(out_pcm + i) = (uint8_t)((int8_t)(*(ssnd_data + i)) + 128);
        }
    } else {
        for (uint32_t i = 0; i < total_samples; i++) {
            *(out_pcm + i * 2)     = *(ssnd_data + i * 2 + 1);
            *(out_pcm + i * 2 + 1) = *(ssnd_data + i * 2);
        }
    }

    clip->format          = LIBAUDIO_FMT_AIFF;
    clip->sample_rate     = sample_rate;
    clip->channels        = channels;
    clip->bits_per_sample = sample_size;
    clip->sample_count    = total_samples / channels;
    clip->data_bytes      = expected_bytes;
    clip->pcm_data        = out_pcm;
    return clip;
}

__attribute__((section(".text.entry")))
bool libcodec_init(libaudio_codec_t* out_codec) {
    if (!out_codec) return false;
    out_codec->abi_version = LIBAUDIO_CODEC_ABI_VERSION;
    out_codec->format_name = "Apple AIFF/AIFC PCM";
    out_codec->can_decode  = aiff_can_decode;
    out_codec->decode      = aiff_decode;
    return true;
}

