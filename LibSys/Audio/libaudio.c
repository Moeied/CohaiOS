#include "libaudio.h"
#include "libaudio_codec.h"

typedef struct codec_node {
    libaudio_codec_t   codec;
    struct codec_node* next;
} codec_node_t;

static codec_node_t* g_codec_list = NULL;

static void libaud_memset(void* dst, uint8_t val, uint32_t len) {
    uint8_t* d = (uint8_t*)dst;
    for (uint32_t i = 0; i < len; i++) *(d + i) = val;
}

static bool api_register_codec(const void* codec_interface,
                               const libaudio_allocator_t* allocator) {
    if (!codec_interface || !allocator || !allocator->alloc) return false;
    const libaudio_codec_t* src = (const libaudio_codec_t*)codec_interface;

    if (src->abi_version != LIBAUDIO_CODEC_ABI_VERSION) return false;
    if (!src->can_decode || !src->decode) return false;

    codec_node_t* node = (codec_node_t*)allocator->alloc(sizeof(codec_node_t));
    if (!node) return false;

    node->codec = *src;
    node->next  = g_codec_list;
    g_codec_list = node;
    return true;
}

static uint32_t api_get_codec_count(void) {
    uint32_t count = 0;
    codec_node_t* curr = g_codec_list;
    while (curr) {
        count++;
        curr = curr->next;
    }
    return count;
}

static libaudio_format_t api_detect_format(const uint8_t* data, uint32_t size) {
    if (!data || size == 0) return LIBAUDIO_FMT_UNKNOWN;
    codec_node_t* curr = g_codec_list;
    while (curr) {
        if (curr->codec.can_decode(data, size)) {
            return LIBAUDIO_FMT_PLUGIN;
        }
        curr = curr->next;
    }
    return LIBAUDIO_FMT_UNKNOWN;
}

static libaudio_clip_t* api_decode_auto(const uint8_t* data,
                                        uint32_t size,
                                        const libaudio_allocator_t* allocator) {
    if (!data || size == 0 || !allocator || !allocator->alloc || !allocator->free) return NULL;

    codec_node_t* curr = g_codec_list;
    while (curr) {
        if (curr->codec.can_decode(data, size)) {
            libaudio_clip_t* clip = curr->codec.decode(data, size, allocator);
            if (clip) return clip;
        }
        curr = curr->next;
    }
    return NULL;
}

static void api_free_clip(libaudio_clip_t* clip, const libaudio_allocator_t* allocator) {
    if (!clip || !allocator || !allocator->free) return;
    if (clip->pcm_data) {
        allocator->free(clip->pcm_data);
    }
    allocator->free(clip);
}

////////////  del 2

static int32_t read_sample_s16(const libaudio_clip_t* clip, uint32_t frame_idx, uint16_t ch) {
    if (frame_idx >= clip->sample_count) return 0;
    uint16_t use_ch = (ch < clip->channels) ? ch : 0;
    uint32_t bytes_per_sample = (uint32_t)clip->bits_per_sample / 8U;
    uint32_t offset = (frame_idx * (uint32_t)clip->channels + (uint32_t)use_ch) * bytes_per_sample;
    const uint8_t* p = clip->pcm_data + offset;

    if (clip->bits_per_sample == 8) {
        return ((int32_t)(*p) - 128) << 8;
    } else if (clip->bits_per_sample == 16) {
        int16_t val = (int16_t)((uint16_t)(*p) | ((uint16_t)(*(p + 1)) << 8));
        return (int32_t)val;
    } else if (clip->bits_per_sample == 24) {
        int32_t val = ((int32_t)(*p) << 8) |
                      ((int32_t)(*(p + 1)) << 16) |
                      ((int32_t)(*(p + 2)) << 24);
        return val >> 16;
    }
    return 0;
}

static libaudio_clip_t* api_convert_pcm(const libaudio_clip_t* src,
                                        uint32_t target_rate,
                                        uint16_t target_channels,
                                        uint16_t target_bits,
                                        const libaudio_allocator_t* allocator) {
    if (!src || !src->pcm_data || src->sample_count == 0 || src->sample_rate == 0) return NULL;
    if (!allocator || !allocator->alloc || !allocator->free) return NULL;
    if (target_rate == 0) target_rate = src->sample_rate;
    if (target_channels == 0 || target_channels > 2) target_channels = src->channels;
    if (target_bits != 8 && target_bits != 16) target_bits = 16;

    uint32_t out_frames = (uint32_t)(((uint64_t)src->sample_count * (uint64_t)target_rate) / (uint64_t)src->sample_rate);
    if (out_frames == 0) out_frames = 1;

    uint32_t bytes_per_frame = (uint32_t)target_channels * ((uint32_t)target_bits / 8U);
    uint32_t out_bytes = out_frames * bytes_per_frame;

    libaudio_clip_t* dst = (libaudio_clip_t*)allocator->alloc(sizeof(libaudio_clip_t));
    uint8_t* out_buf     = (uint8_t*)allocator->alloc(out_bytes);
    if (!dst || !out_buf) {
        if (out_buf) allocator->free(out_buf);
        if (dst)     allocator->free(dst);
        return NULL;
    }

    uint8_t* write_ptr = out_buf;
    for (uint32_t i = 0; i < out_frames; i++) {
        uint64_t pos_fp = ((uint64_t)i * (uint64_t)src->sample_rate << 16) / (uint64_t)target_rate;
        uint32_t idx0 = (uint32_t)(pos_fp >> 16);
        uint32_t frac = (uint32_t)(pos_fp & 0xFFFFU);
        uint32_t idx1 = (idx0 + 1U < src->sample_count) ? (idx0 + 1U) : idx0;

        for (uint16_t c = 0; c < target_channels; c++) {
            int32_t s0 = read_sample_s16(src, idx0, c);
            int32_t s1 = read_sample_s16(src, idx1, c);
            int32_t interpolated = s0 + (((s1 - s0) * (int32_t)frac) >> 16);

            if (target_bits == 16) {
                int16_t s16 = (int16_t)interpolated;
                *write_ptr++ = (uint8_t)(s16 & 0xFF);
                *write_ptr++ = (uint8_t)((s16 >> 8) & 0xFF);
            } else {
                uint8_t u8 = (uint8_t)((interpolated >> 8) + 128);
                *write_ptr++ = u8;
            }
        }
    }

    dst->format          = src->format;
    dst->sample_rate     = target_rate;
    dst->channels        = target_channels;
    dst->bits_per_sample = target_bits;
    dst->sample_count    = out_frames;
    dst->data_bytes      = out_bytes;
    dst->pcm_data        = out_buf;
    return dst;
}

static libaudio_clip_t* api_mix_clips(const libaudio_clip_t* const* clips,
                                      const uint8_t* volumes,
                                      uint32_t clip_count,
                                      uint32_t target_rate,
                                      uint16_t target_channels,
                                      const libaudio_allocator_t* allocator) {
    if (!clips || clip_count == 0 || !allocator || !allocator->alloc || !allocator->free) return NULL;
    if (target_rate == 0) target_rate = 44100;
    if (target_channels == 0 || target_channels > 2) target_channels = 2;

    /* Finn maksimal lengde i mål-frames på tvers av alle klipp */
    uint32_t max_frames = 0;
    for (uint32_t k = 0; k < clip_count; k++) {
        const libaudio_clip_t* c = *(clips + k);
        if (!c || !c->pcm_data || c->sample_count == 0 || c->sample_rate == 0) continue;
        uint32_t frames = (uint32_t)(((uint64_t)c->sample_count * (uint64_t)target_rate) / (uint64_t)c->sample_rate);
        if (frames > max_frames) max_frames = frames;
    }
    if (max_frames == 0) return NULL;

    uint32_t total_samples = max_frames * (uint32_t)target_channels;
    uint32_t accum_bytes   = total_samples * sizeof(int32_t);
    uint32_t out_bytes     = total_samples * sizeof(int16_t);

    int32_t* accum = (int32_t*)allocator->alloc(accum_bytes);
    if (!accum) return NULL;
    libaud_memset(accum, 0, accum_bytes);

    /* Miks hvert klipp inn i 32-bit akkumulatoren med individuell volumskalering */
    for (uint32_t k = 0; k < clip_count; k++) {
        const libaudio_clip_t* c = *(clips + k);
        if (!c || !c->pcm_data || c->sample_count == 0 || c->sample_rate == 0) continue;

        uint8_t vol = volumes ? *(volumes + k) : 255;
        if (vol == 0) continue;

        uint32_t c_frames = (uint32_t)(((uint64_t)c->sample_count * (uint64_t)target_rate) / (uint64_t)c->sample_rate);
        for (uint32_t i = 0; i < c_frames; i++) {
            uint64_t pos_fp = ((uint64_t)i * (uint64_t)c->sample_rate << 16) / (uint64_t)target_rate;
            uint32_t idx0 = (uint32_t)(pos_fp >> 16);
            uint32_t frac = (uint32_t)(pos_fp & 0xFFFFU);
            uint32_t idx1 = (idx0 + 1U < c->sample_count) ? (idx0 + 1U) : idx0;

            for (uint16_t ch = 0; ch < target_channels; ch++) {
                int32_t s0 = read_sample_s16(c, idx0, ch);
                int32_t s1 = read_sample_s16(c, idx1, ch);
                int32_t interp = s0 + (((s1 - s0) * (int32_t)frac) >> 16);
                int32_t scaled = (interp * (int32_t)vol) >> 8;

                uint32_t out_idx = i * (uint32_t)target_channels + (uint32_t)ch;
                *(accum + out_idx) += scaled;
            }
        }
    }

    libaudio_clip_t* out_clip = (libaudio_clip_t*)allocator->alloc(sizeof(libaudio_clip_t));
    uint8_t* out_pcm          = (uint8_t*)allocator->alloc(out_bytes);
    if (!out_clip || !out_pcm) {
        if (out_pcm)  allocator->free(out_pcm);
        if (out_clip) allocator->free(out_clip);
        allocator->free(accum);
        return NULL;
    }

    /* Konverter 32-bit akkumulator til 16-bit PCM med metning (clamping) */
    uint8_t* wp = out_pcm;
    for (uint32_t i = 0; i < total_samples; i++) {
        int32_t v = *(accum + i);
        if (v > 32767)  v = 32767;
        if (v < -32768) v = -32768;
        int16_t s16 = (int16_t)v;
        *wp++ = (uint8_t)(s16 & 0xFF);
        *wp++ = (uint8_t)((s16 >> 8) & 0xFF);
    }

    allocator->free(accum);

    out_clip->format          = LIBAUDIO_FMT_PLUGIN;
    out_clip->sample_rate     = target_rate;
    out_clip->channels        = target_channels;
    out_clip->bits_per_sample = 16;
    out_clip->sample_count    = max_frames;
    out_clip->data_bytes      = out_bytes;
    out_clip->pcm_data        = out_pcm;
    return out_clip;
}

__attribute__((section(".text.entry")))
bool libaudio_init(libaudio_interface_t* out_api) {
    if (!out_api) return false;
    out_api->abi_version     = LIBAUDIO_ABI_VERSION;
    out_api->detect_format   = api_detect_format;
    out_api->decode_auto     = api_decode_auto;
    out_api->convert_pcm     = api_convert_pcm;
    out_api->mix_clips       = api_mix_clips;
    out_api->register_codec  = api_register_codec;
    out_api->get_codec_count = api_get_codec_count;
    out_api->free_clip       = api_free_clip;
    return true;
}

