#include "libaudio_codec.h"

static uint16_t read_le16(const uint8_t* p) {
    return (uint16_t)(*p) | ((uint16_t)(*(p + 1)) << 8);
}

static uint32_t read_le32(const uint8_t* p) {
    return (uint32_t)(*p) |
           ((uint32_t)(*(p + 1)) << 8) |
           ((uint32_t)(*(p + 2)) << 16) |
           ((uint32_t)(*(p + 3)) << 24);
}

static uint32_t read_be32(const uint8_t* p) {
    return ((uint32_t)(*p) << 24) |
           ((uint32_t)(*(p + 1)) << 16) |
           ((uint32_t)(*(p + 2)) << 8) |
           (uint32_t)(*(p + 3));
}

static void wav_memcpy(void* dst, const void* src, uint32_t len) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = 0; i < len; i++) *(d + i) = *(s + i);
}

/* Standard IMA-ADPCM tabeller for 4-bit komprimert WAV (format 0x0011) */
static const int8_t ima_index_table[8 + 8] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const uint16_t ima_step_table[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17,
    19, 21, 23, 25, 28, 31, 34, 37, 41, 45,
    50, 55, 60, 66, 73, 80, 88, 97, 107, 118,
    130, 143, 157, 173, 190, 209, 230, 253, 279, 307,
    337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
    876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358,
    5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767
};

static int16_t ima_decode_nibble(uint8_t nibble, int32_t* predictor, int32_t* step_idx) {
    int32_t step = (int32_t)(*(ima_step_table + *step_idx));
    int32_t diff = step >> 3;
    if (nibble & 1) diff += step >> 2;
    if (nibble & 2) diff += step >> 1;
    if (nibble & 4) diff += step;
    if (nibble & 8) *predictor -= diff;
    else            *predictor += diff;

    if (*predictor > 32767)  *predictor = 32767;
    if (*predictor < -32768) *predictor = -32768;

    *step_idx += (int32_t)(*(ima_index_table + (nibble & 0x0F)));
    if (*step_idx < 0)  *step_idx = 0;
    if (*step_idx > 88) *step_idx = 88;

    return (int16_t)(*predictor);
}

static libaudio_clip_t* decode_ima_adpcm(const uint8_t* src,
                                         uint32_t src_bytes,
                                         uint32_t sample_rate,
                                         uint16_t channels,
                                         uint16_t block_align,
                                         const libaudio_allocator_t* allocator) {
    if (block_align < (uint16_t)(4 * channels)) return NULL;
    uint32_t num_blocks = src_bytes / block_align;
    if (num_blocks == 0) return NULL;

    uint32_t data_bytes_per_block = block_align - (4U * channels);
    uint32_t samples_per_block = 1U + (data_bytes_per_block * 2U) / channels;
    uint32_t total_frames = num_blocks * samples_per_block;
    uint32_t out_bytes = total_frames * channels * sizeof(int16_t);

    libaudio_clip_t* clip = (libaudio_clip_t*)allocator->alloc(sizeof(libaudio_clip_t));
    uint8_t* out_pcm = (uint8_t*)allocator->alloc(out_bytes);
    if (!clip || !out_pcm) {
        if (out_pcm) allocator->free(out_pcm);
        if (clip)    allocator->free(clip);
        return NULL;
    }

    int16_t* dst = (int16_t*)out_pcm;
    for (uint32_t b = 0; b < num_blocks; b++) {
        const uint8_t* blk = src + (b * block_align);
        int32_t pred[1 + 1] = { 0, 0 };
        int32_t sidx[1 + 1] = { 0, 0 };

        for (uint16_t c = 0; c < channels; c++) {
            const uint8_t* hdr = blk + (c * 4);
            pred[c] = (int16_t)read_le16(hdr);
            sidx[c] = *(hdr + 2);
            if (sidx[c] > 88) sidx[c] = 88;
            *dst++ = (int16_t)pred[c];
        }

        const uint8_t* payload = blk + (4 * channels);
        if (channels == 1) {
            for (uint32_t i = 0; i < data_bytes_per_block; i++) {
                uint8_t byte = *(payload + i);
                *dst++ = ima_decode_nibble(byte & 0x0F, &pred[0], &sidx[0]);
                *dst++ = ima_decode_nibble((byte >> 4) & 0x0F, &pred[0], &sidx[0]);
            }
        } else {
            uint32_t words = data_bytes_per_block / 8U;
            for (uint32_t w = 0; w < words; w++) {
                const uint8_t* wptr = payload + (w * 8);
                for (uint32_t byte_i = 0; byte_i < 4; byte_i++) {
                    uint8_t b_l = *(wptr + byte_i);
                    uint8_t b_r = *(wptr + 4 + byte_i);
                    *dst++ = ima_decode_nibble(b_l & 0x0F, &pred[0], &sidx[0]);
                    *dst++ = ima_decode_nibble(b_r & 0x0F, &pred[1], &sidx[1]);
                    *dst++ = ima_decode_nibble((b_l >> 4) & 0x0F, &pred[0], &sidx[0]);
                    *dst++ = ima_decode_nibble((b_r >> 4) & 0x0F, &pred[1], &sidx[1]);
                }
            }
        }
    }

    clip->format          = LIBAUDIO_FMT_WAV;
    clip->sample_rate     = sample_rate;
    clip->channels        = channels;
    clip->bits_per_sample = 16;
    clip->sample_count    = total_frames;
    clip->data_bytes      = out_bytes;
    clip->pcm_data        = out_pcm;
    return clip;
}

static bool wav_can_decode(const uint8_t* data, uint32_t size) {
    if (!data || size < 12) return false;
    return (read_be32(data) == 0x52494646U && read_be32(data + 8) == 0x57415645U);
}

static libaudio_clip_t* wav_decode(const uint8_t* data, uint32_t size, const libaudio_allocator_t* allocator) {
    if (!wav_can_decode(data, size) || !allocator || !allocator->alloc || !allocator->free) return NULL;

    bool has_fmt = false;
    uint16_t audio_format    = 0;
    uint16_t channels        = 0;
    uint32_t sample_rate     = 0;
    uint16_t block_align     = 0;
    uint16_t bits_per_sample = 0;
    const uint8_t* pcm_src   = NULL;
    uint32_t pcm_bytes       = 0;

    uint32_t pos = 12;
    while (pos + 8 <= size) {
        uint32_t chunk_id   = read_be32(data + pos);
        uint32_t chunk_size = read_le32(data + pos + 4);
        if (pos + 8 + chunk_size > size) break;

        const uint8_t* chunk_body = data + pos + 8;
        if (chunk_id == 0x666D7420U) { /* "fmt " */
            if (chunk_size < 16) return NULL;
            audio_format    = read_le16(chunk_body);
            channels        = read_le16(chunk_body + 2);
            sample_rate     = read_le32(chunk_body + 4);
            block_align     = read_le16(chunk_body + 12);
            bits_per_sample = read_le16(chunk_body + 14);
            has_fmt         = true;
        } else if (chunk_id == 0x64617461U) { /* "data" */
            pcm_src   = chunk_body;
            pcm_bytes = chunk_size;
        }

        uint32_t step = 8 + chunk_size + (chunk_size & 1U);
        if (step < 8) break;
        pos += step;
    }

    if (!has_fmt || !pcm_src || pcm_bytes == 0 || channels == 0 || channels > 2 || sample_rate == 0) return NULL;

    if (audio_format == 0x0011) {
        return decode_ima_adpcm(pcm_src, pcm_bytes, sample_rate, channels, block_align, allocator);
    }

    if (audio_format != 1) return NULL;
    if (bits_per_sample != 8 && bits_per_sample != 16 && bits_per_sample != 24) return NULL;

    uint32_t bytes_per_frame = (uint32_t)channels * ((uint32_t)bits_per_sample / 8U);
    libaudio_clip_t* clip = (libaudio_clip_t*)allocator->alloc(sizeof(libaudio_clip_t));
    uint8_t* pcm_copy     = (uint8_t*)allocator->alloc(pcm_bytes);
    if (!clip || !pcm_copy) {
        if (pcm_copy) allocator->free(pcm_copy);
        if (clip)     allocator->free(clip);
        return NULL;
    }

    wav_memcpy(pcm_copy, pcm_src, pcm_bytes);
    clip->format          = LIBAUDIO_FMT_WAV;
    clip->sample_rate     = sample_rate;
    clip->channels        = channels;
    clip->bits_per_sample = bits_per_sample;
    clip->data_bytes      = pcm_bytes;
    clip->sample_count    = pcm_bytes / bytes_per_frame;
    clip->pcm_data        = pcm_copy;
    return clip;
}

__attribute__((section(".text.entry")))
bool libcodec_init(libaudio_codec_t* out_codec) {
    if (!out_codec) return false;
    out_codec->abi_version = LIBAUDIO_CODEC_ABI_VERSION;
    out_codec->format_name = "RIFF/WAV (PCM & IMA-ADPCM)";
    out_codec->can_decode  = wav_can_decode;
    out_codec->decode      = wav_decode;
    return true;
}

