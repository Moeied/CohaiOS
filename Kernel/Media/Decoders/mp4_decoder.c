/* =======================================================================
 * COHAI-OS STREAMING MP4 / ISO BASE MEDIA FILE FORMAT DECODER
 * Fil: Kernel/Media/Decoders/mp4_decoder.c
 * DESCRIPTION: Strømmer ISO BMFF/MP4-bokser (ftyp, moov, mvhd, trak, tkhd,
 *              mdia, hdlr, mdat) via 64 KB sliding-window uten å laste hele
 *              filen inn i RAM.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../media_internal.h"
#include "memory_manager.h"

#define MAX_MP4_FRAME_BYTES (320U * 240U * 4U)

typedef struct {
    uint8_t b0, b1, b2, b3, b4, b5, b6, b7, b8, b9, b10, b11;
} mp4_hdr12_t;

typedef struct {
    uint64_t q0, q1, q2, q3, q4, q5, q6, q7, q8, q9, q10, q11, q12, q13, q14, q15;
} mp4_buf128_t;

typedef struct {
    uint32_t mdat_start;
    uint32_t mdat_end;
    uint32_t frame_bytes;
    uint8_t *frame_buf;
} mp4_ctx_t;

static uint32_t mp4_read_be32(const uint8_t *p) {
    return ((uint32_t)(*(p + 0)) << 24) |
           ((uint32_t)(*(p + 1)) << 16) |
           ((uint32_t)(*(p + 2)) << 8) |
           (uint32_t)(*(p + 3));
}

static bool mp4_box_is(const uint8_t *p, const char *fourcc) {
    return (*(p + 0) == (uint8_t)*(fourcc + 0) &&
            *(p + 1) == (uint8_t)*(fourcc + 1) &&
            *(p + 2) == (uint8_t)*(fourcc + 2) &&
            *(p + 3) == (uint8_t)*(fourcc + 3));
}

static bool mp4_probe(const uint8_t *header, uint32_t size) {
    if (!header || size < 12U) return false;
    return mp4_box_is(header + 4, "ftyp");
}

static void mp4_parse_trak_stream(media_session_t *session, uint32_t trak_off, uint32_t trak_len) {
    uint32_t pos = 0U;
    uint32_t w = 0U, h = 0U;
    bool is_video = false;
    bool is_audio = false;

    mp4_hdr12_t bh_s;
    uint8_t *bh = &bh_s.b0;

    while (pos + 8U <= trak_len) {
        if (!media_stream_read(session, trak_off + pos, bh, 8U)) break;
        uint32_t box_sz = mp4_read_be32(bh);
        if (box_sz < 8U || (pos + box_sz) > trak_len) break;

        uint32_t pay_off = trak_off + pos + 8U;
        uint32_t pay_len = box_sz - 8U;

        if (mp4_box_is(bh + 4, "tkhd") && pay_len >= 84U) {
            mp4_buf128_t tk_s;
            uint8_t *tk = (uint8_t *)&tk_s.q0;
            uint32_t to_read = (pay_len < 104U) ? pay_len : 104U;
            if (media_stream_read(session, pay_off, tk, to_read)) {
                uint8_t version = *(tk + 0);
                uint32_t dim_off = (version == 1U) ? 88U : 76U;
                if (dim_off + 8U <= to_read) {
                    w = mp4_read_be32(tk + dim_off) >> 16;
                    h = mp4_read_be32(tk + dim_off + 4U) >> 16;
                }
            }
        } else if (mp4_box_is(bh + 4, "mdia")) {
            uint32_t mpos = 0U;
            while (mpos + 8U <= pay_len) {
                if (!media_stream_read(session, pay_off + mpos, bh, 8U)) break;
                uint32_t msz = mp4_read_be32(bh);
                if (msz < 8U || (mpos + msz) > pay_len) break;
                if (mp4_box_is(bh + 4, "hdlr") && msz >= 20U) {
                    mp4_hdr12_t hd_s;
                    uint8_t *hd = &hd_s.b0;
                    if (media_stream_read(session, pay_off + mpos + 16U, hd, 4U)) {
                        if (mp4_box_is(hd, "vide")) is_video = true;
                        if (mp4_box_is(hd, "soun")) is_audio = true;
                    }
                }
                mpos += msz;
            }
        }
        pos += box_sz;
    }

    if (is_video) {
        session->info.has_video = true;
        if (w > 0U && h > 0U) {
            session->info.width  = w;
            session->info.height = h;
        }
    }
    if (is_audio) {
        session->info.has_audio = true;
    }
}

static bool mp4_open(media_session_t *session) {
    if (!session || session->file_size < 16U) return false;

    mp4_ctx_t *ctx = (mp4_ctx_t *)memory_manager_allocate(sizeof(mp4_ctx_t));
    if (!ctx) return false;
    ctx->mdat_start  = 0U;
    ctx->mdat_end    = 0U;
    ctx->frame_bytes = 0U;
    ctx->frame_buf   = NULL;

    uint32_t size = session->file_size;
    uint32_t pos = 0U;
    uint32_t timescale = 1000U;
    uint32_t duration  = 0U;

    mp4_hdr12_t bh_s;
    uint8_t *bh = &bh_s.b0;

    while (pos + 8U <= size) {
        if (!media_stream_read(session, pos, bh, 8U)) break;
        uint32_t box_sz = mp4_read_be32(bh);
        if (box_sz < 8U || (pos + box_sz) > size) break;

        if (mp4_box_is(bh + 4, "moov")) {
            uint32_t moov_off = pos + 8U;
            uint32_t moov_len = box_sz - 8U;
            uint32_t mpos = 0U;

            while (mpos + 8U <= moov_len) {
                if (!media_stream_read(session, moov_off + mpos, bh, 8U)) break;
                uint32_t sub_sz = mp4_read_be32(bh);
                if (sub_sz < 8U || (mpos + sub_sz) > moov_len) break;

                if (mp4_box_is(bh + 4, "mvhd") && sub_sz >= 28U) {
                    mp4_buf128_t mv_s;
                    uint8_t *mv = (uint8_t *)&mv_s.q0;
                    if (media_stream_read(session, moov_off + mpos + 8U, mv, 24U)) {
                        if (*(mv + 0) == 0U) {
                            timescale = mp4_read_be32(mv + 12U);
                            duration  = mp4_read_be32(mv + 16U);
                        }
                    }
                } else if (mp4_box_is(bh + 4, "trak")) {
                    mp4_parse_trak_stream(session, moov_off + mpos + 8U, sub_sz - 8U);
                }
                mpos += sub_sz;
            }
        } else if (mp4_box_is(bh + 4, "mdat")) {
            ctx->mdat_start = pos + 8U;
            ctx->mdat_end   = pos + box_sz;
        }
        pos += box_sz;
    }

    session->info.fps = 24U;
    if (timescale > 0U && duration > 0U) {
        uint32_t secs = duration / timescale;
        session->info.total_frames = secs * session->info.fps;
    }

    if (session->info.width > 0U && session->info.height > 0U && ctx->mdat_start > 0U) {
        uint32_t fb = session->info.width * session->info.height * 3U;
        if (fb <= MAX_MP4_FRAME_BYTES) {
            ctx->frame_buf = (uint8_t *)memory_manager_allocate(fb);
            if (ctx->frame_buf) ctx->frame_bytes = fb;
        }
    }

    session->info.media_type = session->info.has_video ? MEDIA_TYPE_VIDEO : MEDIA_TYPE_AUDIO;
    session->cursor_offset   = ctx->mdat_start;
    session->decoder_ctx     = ctx;
    return true;
}

static int mp4_decode_next_frame(media_session_t *session, uint32_t *out_rgba_buf, uint32_t max_pixels) {
    if (!session || !session->decoder_ctx || !out_rgba_buf) return -1;
    mp4_ctx_t *ctx = (mp4_ctx_t *)session->decoder_ctx;

    if (ctx->frame_buf == NULL || ctx->frame_bytes == 0U || ctx->mdat_start == 0U) {
        return 0;
    }

    if (session->cursor_offset + ctx->frame_bytes > ctx->mdat_end) {
        return 0; /* EOF */
    }

    if (!media_stream_read(session, session->cursor_offset, ctx->frame_buf, ctx->frame_bytes)) {
        return -1;
    }
    session->cursor_offset += ctx->frame_bytes;

    uint32_t total_px = session->info.width * session->info.height;
    if (total_px > max_pixels) total_px = max_pixels;

    const uint8_t *src = ctx->frame_buf;
    for (uint32_t i = 0U; i < total_px; i++) {
        uint8_t r = *(src + (i * 3U) + 0);
        uint8_t g = *(src + (i * 3U) + 1);
        uint8_t b = *(src + (i * 3U) + 2);
        *(out_rgba_buf + i) = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
    }

    session->current_frame++;
    return 1;
}

static bool mp4_seek_frame(media_session_t *session, uint32_t frame_index) {
    if (!session || !session->decoder_ctx) return false;
    mp4_ctx_t *ctx = (mp4_ctx_t *)session->decoder_ctx;
    if (frame_index == 0U) {
        session->cursor_offset = ctx->mdat_start;
        session->current_frame = 0U;
        return true;
    }
    return false;
}

static void mp4_close(media_session_t *session) {
    if (session && session->decoder_ctx) {
        mp4_ctx_t *ctx = (mp4_ctx_t *)session->decoder_ctx;
        if (ctx->frame_buf) {
            memory_manager_free(ctx->frame_buf);
            ctx->frame_buf = NULL;
        }
        memory_manager_free(ctx);
        session->decoder_ctx = NULL;
    }
}

static const media_decoder_t mp4_media_decoder = {
    .name              = "MP4",
    .probe             = mp4_probe,
    .open              = mp4_open,
    .decode_next_frame = mp4_decode_next_frame,
    .seek_frame        = mp4_seek_frame,
    .close             = mp4_close
};

const media_decoder_t* mp4_get_media_decoder(void) {
    return &mp4_media_decoder;
}
