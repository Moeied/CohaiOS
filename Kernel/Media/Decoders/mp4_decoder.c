/* =======================================================================
 * COHAI-OS MP4 / ISO BASE MEDIA FILE FORMAT DECODER
 * Fil: Kernel/Media/Decoders/mp4_decoder.c
 * DESCRIPTION: Parser ISO BMFF/MP4-bokser (ftyp, moov, mvhd, trak, tkhd,
 *              mdia, hdlr, mdat), leser videooppløsning og varighet,
 *              og registrerer seg i media_manager.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../media_internal.h"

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

static void mp4_parse_trak(const uint8_t *trak_data, uint32_t trak_len, media_session_t *session) {
    uint32_t pos = 0;
    uint32_t w = 0, h = 0;
    bool is_video = false;
    bool is_audio = false;

    while (pos + 8U <= trak_len) {
        uint32_t box_sz = mp4_read_be32(trak_data + pos);
        if (box_sz < 8U || (pos + box_sz) > trak_len) break;

        const uint8_t *type    = trak_data + pos + 4U;
        const uint8_t *payload = trak_data + pos + 8U;
        uint32_t pay_len       = box_sz - 8U;

        if (mp4_box_is(type, "tkhd") && pay_len >= 84U) {
            uint8_t version = *(payload + 0);
            uint32_t dim_off = (version == 1U) ? 88U : 76U;
            if (dim_off + 8U <= pay_len) {
                /* 16.16 fixed-point bredde og høyde */
                w = mp4_read_be32(payload + dim_off) >> 16;
                h = mp4_read_be32(payload + dim_off + 4U) >> 16;
            }
        } else if (mp4_box_is(type, "mdia")) {
            uint32_t mpos = 0;
            while (mpos + 8U <= pay_len) {
                uint32_t msz = mp4_read_be32(payload + mpos);
                if (msz < 8U || (mpos + msz) > pay_len) break;
                if (mp4_box_is(payload + mpos + 4U, "hdlr") && msz >= 20U) {
                    const uint8_t *handler = payload + mpos + 16U;
                    if (mp4_box_is(handler, "vide")) is_video = true;
                    if (mp4_box_is(handler, "soun")) is_audio = true;
                }
                mpos += msz;
            }
        }
        pos += box_sz;
    }

    if (is_video) {
        session->info.has_video = true;
        if (w > 0 && h > 0) {
            session->info.width  = w;
            session->info.height = h;
        }
    }
    if (is_audio) {
        session->info.has_audio = true;
    }
}

static bool mp4_open(media_session_t *session) {
    if (!session || !session->file_data || session->file_size < 16U) return false;

    const uint8_t *data = session->file_data;
    uint32_t size = session->file_size;
    uint32_t pos = 0;
    uint32_t timescale = 1000U;
    uint32_t duration  = 0U;

    while (pos + 8U <= size) {
        uint32_t box_sz = mp4_read_be32(data + pos);
        if (box_sz < 8U || (pos + box_sz) > size) break;

        if (mp4_box_is(data + pos + 4U, "moov")) {
            const uint8_t *moov = data + pos + 8U;
            uint32_t moov_len   = box_sz - 8U;
            uint32_t mpos       = 0;

            while (mpos + 8U <= moov_len) {
                uint32_t sub_sz = mp4_read_be32(moov + mpos);
                if (sub_sz < 8U || (mpos + sub_sz) > moov_len) break;

                if (mp4_box_is(moov + mpos + 4U, "mvhd") && sub_sz >= 28U) {
                    uint8_t ver = *(moov + mpos + 8U);
                    if (ver == 0U) {
                        timescale = mp4_read_be32(moov + mpos + 20U);
                        duration  = mp4_read_be32(moov + mpos + 24U);
                    }
                } else if (mp4_box_is(moov + mpos + 4U, "trak")) {
                    mp4_parse_trak(moov + mpos + 8U, sub_sz - 8U, session);
                }
                mpos += sub_sz;
            }
            break;
        }
        pos += box_sz;
    }

    session->info.fps = 25U;
    if (timescale > 0 && duration > 0) {
        uint32_t secs = duration / timescale;
        session->info.total_frames = secs * session->info.fps;
    }
    session->info.media_type = session->info.has_video ? MEDIA_TYPE_VIDEO : MEDIA_TYPE_AUDIO;
    return true;
}

static int mp4_decode_next_frame(media_session_t *session, uint32_t *out_rgba_buf, uint32_t max_pixels) {
    (void)session;
    (void)out_rgba_buf;
    (void)max_pixels;
    /* ISO BMFF boks- og sporpulsing klar; H.264/AAC-dekodere kobles på i neste steg */
    return 0;
}

static void mp4_close(media_session_t *session) {
    (void)session;
}

static const media_decoder_t mp4_media_decoder = {
    .name              = "MP4",
    .probe             = mp4_probe,
    .open              = mp4_open,
    .decode_next_frame = mp4_decode_next_frame,
    .seek_frame        = NULL,
    .close             = mp4_close
};

const media_decoder_t* mp4_get_media_decoder(void) {
    return &mp4_media_decoder;
}
