/* =======================================================================
 * COHAI-OS STREAMING AVI (RIFF) CONTAINER & VIDEO DECODER
 * Fil: Kernel/Media/Decoders/avi_decoder.c
 * DESCRIPTION: Strømmer RIFF/AVI-headere og videorammer direkte via 64 KB
 *              sliding-window buffer uten å laste hele filen inn i RAM.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../media_internal.h"
#include "memory_manager.h"
#include "audio_manager.h"

#define MAX_STREAM_FRAME_BYTES (320U * 240U * 4U)

typedef struct {
    uint32_t movi_start;
    uint32_t movi_end;
    uint32_t bit_count;
    uint32_t compression; /* 0 = BI_RGB, 0x20424944 = 'DIB ' */
    uint16_t audio_bits;
    uint8_t *frame_buf;
    uint32_t frame_buf_cap;
} avi_ctx_t;

static uint32_t avi_read_u32(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint16_t avi_read_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static bool avi_fourcc_eq(const uint8_t *p, const char *cc) {
    return (p[0] == (uint8_t)cc[0] &&
            p[1] == (uint8_t)cc[1] &&
            p[2] == (uint8_t)cc[2] &&
            p[3] == (uint8_t)cc[3]);
}

static bool avi_probe(const uint8_t *header, uint32_t size) {
    if (!header || size < 12U) return false;
    return (avi_fourcc_eq(header, "RIFF") && avi_fourcc_eq(header + 8, "AVI "));
}

static bool avi_open(media_session_t *session) {
    if (!session || session->file_size < 64U) return false;

    avi_ctx_t *ctx = (avi_ctx_t *)memory_manager_allocate(sizeof(avi_ctx_t));
    if (!ctx) return false;
    ctx->movi_start    = 0;
    ctx->movi_end      = 0;
    ctx->bit_count     = 24;
    ctx->compression   = 0;
    ctx->audio_bits    = 16U;
    ctx->frame_buf     = NULL;
    ctx->frame_buf_cap = 0;

    uint32_t size = session->file_size;
    uint32_t pos = 12U;
    uint8_t hdr[12];

    while (pos + 8U <= size) {
        if (!media_stream_read(session, pos, hdr, 8U)) break;
        uint32_t chunk_size = avi_read_u32(hdr + 4);
        uint32_t padded = (chunk_size + 1U) & ~1U;

        if (avi_fourcc_eq(hdr, "LIST") && pos + 12U <= size) {
            if (!media_stream_read(session, pos + 8U, hdr + 8, 4U)) break;
            const uint8_t *list_type = hdr + 8;

            if (avi_fourcc_eq(list_type, "hdrl")) {
                uint32_t sub = pos + 12U;
                uint32_t list_end = pos + 8U + chunk_size;
                if (list_end > size) list_end = size;

                while (sub + 8U <= list_end) {
                    uint8_t shdr[12];
                    if (!media_stream_read(session, sub, shdr, 8U)) break;
                    uint32_t sc_size = avi_read_u32(shdr + 4);
                    uint32_t sc_pad  = (sc_size + 1U) & ~1U;

                    if (avi_fourcc_eq(shdr, "avih") && sc_size >= 40U) {
                        uint8_t avih_buf[40];
                        if (media_stream_read(session, sub + 8U, avih_buf, 40U)) {
                            uint32_t us_per_frame = avi_read_u32(avih_buf + 0);
                            session->info.total_frames = avi_read_u32(avih_buf + 16);
                            session->info.width        = avi_read_u32(avih_buf + 32);
                            session->info.height       = avi_read_u32(avih_buf + 36);
                            session->info.fps          = (us_per_frame > 0U) ? (1000000U / us_per_frame) : 25U;
                        }
                    } else if (avi_fourcc_eq(shdr, "LIST") && sub + 12U <= list_end) {
                        if (media_stream_read(session, sub + 8U, shdr + 8, 4U) && avi_fourcc_eq(shdr + 8, "strl")) {
                            uint32_t sp = sub + 12U;
                            uint32_t se = sub + 8U + sc_size;
                            if (se > list_end) se = list_end;
                            bool is_vid = false;
                            bool is_aud = false;

                            while (sp + 8U <= se) {
                                uint8_t lhdr[8];
                                if (!media_stream_read(session, sp, lhdr, 8U)) break;
                                uint32_t lsz = avi_read_u32(lhdr + 4);

                                if (avi_fourcc_eq(lhdr, "strh") && lsz >= 8U) {
                                    uint8_t fcc[4];
                                    if (media_stream_read(session, sp + 8U, fcc, 4U)) {
                                        if (avi_fourcc_eq(fcc, "vids")) { is_vid = true; session->info.has_video = true; }
                                        if (avi_fourcc_eq(fcc, "auds")) { is_aud = true; session->info.has_audio = true; }
                                    }
                                } else if (avi_fourcc_eq(lhdr, "strf")) {
                                    if (is_vid && lsz >= 40U) {
                                        uint8_t bih[40];
                                        if (media_stream_read(session, sp + 8U, bih, 40U)) {
                                            ctx->bit_count   = avi_read_u16(bih + 14);
                                            ctx->compression = avi_read_u32(bih + 16);
                                        }
                                    } else if (is_aud && lsz >= 16U) {
                                        uint8_t wf[16];
                                        if (media_stream_read(session, sp + 8U, wf, 16U)) {
                                            session->info.channels    = avi_read_u16(wf + 2);
                                            session->info.sample_rate = avi_read_u32(wf + 4);
                                            uint16_t bps = avi_read_u16(wf + 14);
                                            ctx->audio_bits = (bps == 8U || bps == 16U) ? bps : 16U;
                                        }
                                    }
                                }
                                sp += 8U + ((lsz + 1U) & ~1U);
                            }
                        }
                    }
                    sub += 8U + sc_pad;
                }
            } else if (avi_fourcc_eq(list_type, "movi")) {
                ctx->movi_start = pos + 12U;
                ctx->movi_end   = pos + 8U + chunk_size;
                if (ctx->movi_end > size) ctx->movi_end = size;
                break;
            }
        }
        pos += 8U + padded;
    }

    if (ctx->movi_start == 0U || session->info.width == 0U || session->info.height == 0U) {
        return false;
    }

    static uint8_t *shared_avi_frame_buf = NULL;
    if (shared_avi_frame_buf == NULL) {
        shared_avi_frame_buf = (uint8_t *)memory_manager_allocate(MAX_STREAM_FRAME_BYTES);
        if (!shared_avi_frame_buf) {
            memory_manager_free(ctx);
            return false;
        }
    }
    ctx->frame_buf = shared_avi_frame_buf;
    ctx->frame_buf_cap = MAX_STREAM_FRAME_BYTES;

    session->info.media_type = MEDIA_TYPE_VIDEO;
    session->cursor_offset   = ctx->movi_start;
    session->decoder_ctx     = ctx;
    return true;
}

static int avi_decode_next_frame(media_session_t *session, uint32_t *out_rgba_buf, uint32_t max_pixels) {
    if (!session || !session->decoder_ctx || !out_rgba_buf) return -1;
    avi_ctx_t *ctx = (avi_ctx_t *)session->decoder_ctx;

    while (session->cursor_offset + 8U <= ctx->movi_end) {
        uint8_t chunk_hdr[8];
        uint32_t cur_pos = session->cursor_offset;
        if (!media_stream_read(session, cur_pos, chunk_hdr, 8U)) return -1;

        uint32_t csize = avi_read_u32(chunk_hdr + 4);
        uint32_t next_off = cur_pos + 8U + ((csize + 1U) & ~1U);
        if (next_off > ctx->movi_end) break;

        session->cursor_offset = next_off;

        /* Strøm PCM-lydchunks ("01wb") fortløpende til lydkortets DMA-ringbuffer */
        if ((*(chunk_hdr + 2) == 'w' && *(chunk_hdr + 3) == 'b') && csize > 0U && csize <= ctx->frame_buf_cap) {
            if (session->info.has_audio && media_stream_read(session, cur_pos + 8U, ctx->frame_buf, csize)) {
                audio_stream_pcm(ctx->frame_buf,
                                 csize,
                                 session->info.sample_rate,
                                 (uint16_t)session->info.channels,
                                 ctx->audio_bits);
            }
            continue;
        }

        /* Dekod videorammer ("00db" / "00dc") */
        if ((chunk_hdr[2] == 'd' && (chunk_hdr[3] == 'b' || chunk_hdr[3] == 'c')) && csize > 0U && csize <= ctx->frame_buf_cap) {
            if (!media_stream_read(session, cur_pos + 8U, ctx->frame_buf, csize)) return -1;

            const uint8_t *frame_bytes = ctx->frame_buf;
            uint32_t w = session->info.width;
            uint32_t h = session->info.height;
            uint32_t total_px = w * h;
            if (total_px > max_pixels) total_px = max_pixels;

            if ((ctx->compression == 0U || ctx->compression == 0x20424944U) && ctx->bit_count == 24U && csize >= (w * h * 3U)) {
                uint32_t stride = ((w * 3U) + 3U) & ~3U;
                for (uint32_t y = 0; y < h; y++) {
                    uint32_t src_y = (h - 1U) - y;
                    const uint8_t *row = frame_bytes + (src_y * stride);
                    for (uint32_t x = 0; x < w; x++) {
                        uint32_t dst_idx = (y * w) + x;
if (dst_idx >= total_px) break;
uint8_t b = row[(x * 3U) + 0];
uint8_t g = row[(x * 3U) + 1];
uint8_t r = row[(x * 3U) + 2];
out_rgba_buf[dst_idx] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}
}
session->current_frame++;
return 1;
} else if ((ctx->compression == 0U || ctx->compression == 0x20424944U) && ctx->bit_count == 32U && csize >= (w * h * 4U)) {
for (uint32_t i = 0; i < total_px; i++) {
uint8_t b = frame_bytes[(i * 4U) + 0];
uint8_t g = frame_bytes[(i * 4U) + 1];
uint8_t r = frame_bytes[(i * 4U) + 2];
out_rgba_buf[i] = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}
session->current_frame++;
return 1;
}
}
}
return 0; /* EOF */
}
static bool avi_seek_frame(media_session_t *session, uint32_t frame_index) {
if (!session || !session->decoder_ctx) return false;
avi_ctx_t *ctx = (avi_ctx_t *)session->decoder_ctx;
if (frame_index == 0U) {
session->cursor_offset = ctx->movi_start;
session->current_frame = 0U;
return true;
}
return false;
}
static void avi_close(media_session_t *session) {
    if (session && session->info.has_audio) {
        audio_stop();
    }
    if (session && session->decoder_ctx) {
        avi_ctx_t *ctx = (avi_ctx_t *)session->decoder_ctx;
        ctx->frame_buf = NULL;
        memory_manager_free(ctx);
        session->decoder_ctx = NULL;
    }
}
static const media_decoder_t avi_media_decoder = {
.name              = "AVI",
.probe             = avi_probe,
.open              = avi_open,
.decode_next_frame = avi_decode_next_frame,
.seek_frame        = avi_seek_frame,
.close             = avi_close
};
const media_decoder_t* avi_get_media_decoder(void) {
return &avi_media_decoder;
}
