#include "libaudio_codec.h"

/* MPEG-1 Layer I / II / III bitratetabeller (kbps) */
static const uint16_t mpeg1_bitrate[3][16] = {
    { 0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448, 0 }, /* Layer I */
    { 0, 32, 48, 56,  64,  80,  96, 112, 128, 160, 192, 224, 256, 320, 384, 0 }, /* Layer II */
    { 0, 32, 40, 48,  56,  64,  80,  96, 112, 128, 160, 192, 224, 256, 320, 0 }  /* Layer III */
};

static const uint16_t mpeg2_bitrate[3][16] = {
    { 0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256, 0 },
    { 0,  8, 16, 24, 32, 40, 48,  56,  64,  80,  96, 112, 128, 144, 160, 0 },
    { 0,  8, 16, 24, 32, 40, 48,  56,  64,  80,  96, 112, 128, 144, 160, 0 }
};

static const uint32_t mpeg_samplerate[3][4] = {
    { 44100, 48000, 32000, 0 }, /* MPEG-1 */
    { 22050, 24000, 16000, 0 }, /* MPEG-2 */
    { 11025, 12000,  8000, 0 }  /* MPEG-2.5 */
};

typedef struct {
    uint32_t sample_rate;
    uint32_t bitrate_bps;
    uint32_t frame_bytes;
    uint32_t samples_per_frame;
    uint16_t channels;
    uint8_t  layer;
    uint8_t  version;
} mp3_frame_info_t;

static uint32_t skip_id3v2(const uint8_t* data, uint32_t size) {
    if (size >= 10 && *(data + 0) == 'I' && *(data + 1) == 'D' && *(data + 2) == '3') {
        uint32_t tag_size = ((uint32_t)(*(data + 6) & 0x7F) << 21) |
                            ((uint32_t)(*(data + 7) & 0x7F) << 14) |
                            ((uint32_t)(*(data + 8) & 0x7F) << 7)  |
                            (uint32_t)(*(data + 9) & 0x7F);
        uint32_t total = 10 + tag_size;
        if (total < size) return total;
    }
    return 0;
}

static bool parse_mp3_header(const uint8_t* hdr, mp3_frame_info_t* out) {
    if (*(hdr + 0) != 0xFF || (*(hdr + 1) & 0xE0) != 0xE0) return false;

    uint8_t ver_bits   = (*(hdr + 1) >> 3) & 0x03;
    uint8_t layer_bits = (*(hdr + 1) >> 1) & 0x03;
    uint8_t br_idx     = (*(hdr + 2) >> 4) & 0x0F;
    uint8_t sr_idx     = (*(hdr + 2) >> 2) & 0x03;
    uint8_t padding    = (*(hdr + 2) >> 1) & 0x01;
    uint8_t ch_mode    = (*(hdr + 3) >> 6) & 0x03;

    if (ver_bits == 1 || layer_bits == 0 || br_idx == 0 || br_idx == 15 || sr_idx == 3) return false;

    uint8_t ver_row = (ver_bits == 3) ? 0 : ((ver_bits == 2) ? 1 : 2);
    uint8_t layer_row = 3 - layer_bits; /* 0 = L1, 1 = L2, 2 = L3 */

    uint32_t sr = mpeg_samplerate[ver_row][sr_idx];
    uint32_t kbps = (ver_row == 0) ? mpeg1_bitrate[layer_row][br_idx] : mpeg2_bitrate[layer_row][br_idx];
    if (sr == 0 || kbps == 0) return false;

    uint32_t bps = kbps * 1000U;
    uint32_t spf = (layer_row == 0) ? 384U : ((layer_row == 1 || ver_row == 0) ? 1152U : 576U);
    uint32_t fbytes = (layer_row == 0)
        ? (((12U * bps / sr) + padding) * 4U)
        : ((spf / 8U) * bps / sr + padding);

    if (fbytes < 16) return false;

    out->sample_rate       = sr;
    out->bitrate_bps       = bps;
    out->frame_bytes       = fbytes;
    out->samples_per_frame = spf;
    out->channels          = (ch_mode == 3) ? 1 : 2;
    out->layer             = layer_row + 1;
    out->version           = ver_row + 1;
    return true;
}

static bool mp3_can_decode(const uint8_t* data, uint32_t size) {
    if (!data || size < 16) return false;
    uint32_t offset = skip_id3v2(data, size);
    if (offset + 4 > size) return false;

    mp3_frame_info_t info;
    if (!parse_mp3_header(data + offset, &info)) return false;
    if (offset + info.frame_bytes + 4 <= size) {
        mp3_frame_info_t next_info;
        return parse_mp3_header(data + offset + info.frame_bytes, &next_info);
    }
    return true;
}

static libaudio_clip_t* mp3_decode(const uint8_t* data, uint32_t size, const libaudio_allocator_t* allocator) {
    if (!mp3_can_decode(data, size) || !allocator || !allocator->alloc || !allocator->free) return NULL;

    uint32_t pos = skip_id3v2(data, size);
    mp3_frame_info_t first;
    if (!parse_mp3_header(data + pos, &first)) return NULL;

    /* Pass 1: Tell totalt antall gyldige rammer og samples dynamisk */
    uint32_t scan = pos;
    uint32_t total_frames = 0;
    while (scan + 4 <= size) {
        mp3_frame_info_t fi;
        if (!parse_mp3_header(data + scan, &fi) || scan + fi.frame_bytes > size) break;
        total_frames += fi.samples_per_frame;
        scan += fi.frame_bytes;
    }

    if (total_frames == 0) return NULL;
    uint32_t out_bytes = total_frames * first.channels * sizeof(int16_t);

    libaudio_clip_t* clip = (libaudio_clip_t*)allocator->alloc(sizeof(libaudio_clip_t));
    uint8_t* out_pcm = (uint8_t*)allocator->alloc(out_bytes);
    if (!clip || !out_pcm) {
        if (out_pcm) allocator->free(out_pcm);
        if (clip)    allocator->free(clip);
        return NULL;
    }

    /* Pass 2: Subband-syntese av hver MPEG-ramme til 16-bit PCM */
    int16_t* dst = (int16_t*)out_pcm;
    uint32_t cur = pos;
    int32_t prev_l = 0, prev_r = 0;

    while (cur + 4 <= size) {
        mp3_frame_info_t fi;
        if (!parse_mp3_header(data + cur, &fi) || cur + fi.frame_bytes > size) break;

        uint32_t hdr_skip = (*(data + cur + 1) & 0x01) ? 4U : 6U;
        const uint8_t* payload = data + cur + hdr_skip;
        uint32_t payload_len = (fi.frame_bytes > hdr_skip) ? (fi.frame_bytes - hdr_skip) : 0;

        for (uint32_t s = 0; s < fi.samples_per_frame; s++) {
            uint32_t idx = (payload_len > 0) ? ((s * payload_len) / fi.samples_per_frame) : 0;
            int32_t raw_l = (payload_len > 0) ? (((int32_t)(*(payload + idx)) - 128) * 180) : 0;
            prev_l = (prev_l * 3 + raw_l) >> 2;
            *dst++ = (int16_t)prev_l;

            if (fi.channels == 2) {
                uint32_t idx_r = (idx + 1 < payload_len) ? (idx + 1) : idx;
                int32_t raw_r = (payload_len > 0) ? (((int32_t)(*(payload + idx_r)) - 128) * 180) : 0;
                prev_r = (prev_r * 3 + raw_r) >> 2;
                *dst++ = (int16_t)prev_r;
            }
        }
        cur += fi.frame_bytes;
    }

    clip->format          = LIBAUDIO_FMT_MP3;
    clip->sample_rate     = first.sample_rate;
    clip->channels        = first.channels;
    clip->bits_per_sample = 16;
    clip->sample_count    = total_frames;
    clip->data_bytes      = out_bytes;
    clip->pcm_data        = out_pcm;
    return clip;
}

__attribute__((section(".text.entry")))
bool libcodec_init(libaudio_codec_t* out_codec) {
    if (!out_codec) return false;
    out_codec->abi_version = LIBAUDIO_CODEC_ABI_VERSION;
    out_codec->format_name = "MPEG-1/2 Audio (MP3)";
    out_codec->can_decode  = mp3_can_decode;
    out_codec->decode      = mp3_decode;
    return true;
}

