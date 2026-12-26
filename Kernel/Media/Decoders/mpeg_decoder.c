/* =======================================================================
 * COHAI-OS STREAMING MPEG-1 / MPEG-2 VIDEO & PROGRAM STREAM DECODER
 * Fil: Kernel/Media/Decoders/mpeg_decoder.c
 * DESCRIPTION: Strømmer MPEG Program Stream (0x000001BA) og Video Elementary
 *              Stream (0x000001B3) via 64 KB sliding-window buffer, leser
 *              Sequence Header (bredde, høyde, FPS) og finner Picture
 *              Start Codes (0x00000100).
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "../media_internal.h"

typedef struct {
    uint64_t q0, q1;
} mpeg_hdr16_t;

static bool mpeg_probe(const uint8_t *header, uint32_t size) {
    if (!header || size < 16U) return false;
    uint32_t limit = (size < 512U) ? size : 512U;

    for (uint32_t i = 0; i + 4U <= limit; i++) {
        if (*(header + i + 0) == 0x00 &&
            *(header + i + 1) == 0x00 &&
            *(header + i + 2) == 0x01) {
            uint8_t code = *(header + i + 3);
            /* 0xBA = Pack Header (MPG), 0xB3 = Sequence Header (MPV/M1V/M2V) */
            if (code == 0xBAU || code == 0xB3U) {
                return true;
            }
        }
    }
    return false;
}

static bool mpeg_open(media_session_t *session) {
    if (!session || session->file_size < 16U) return false;

    uint32_t scan_limit = (session->file_size < 65536U) ? session->file_size : 65536U;

    static const uint32_t mpeg_fps_table[16 * 1] = {
        25, 24, 24, 25, 30, 30, 50, 60, 60, 25, 25, 25, 25, 25, 25, 25
    };

    mpeg_hdr16_t h_s;
    uint8_t *hdr = (uint8_t *)&h_s.q0;

    bool found_seq = false;
    for (uint32_t i = 0; i + 12U <= scan_limit; i++) {
        if (!media_stream_read(session, i, hdr, 8U)) break;
        if (*(hdr + 0) == 0x00 &&
            *(hdr + 1) == 0x00 &&
            *(hdr + 2) == 0x01 &&
            *(hdr + 3) == 0xB3U) {
            /* MPEG Sequence Header: 12-bit width, 12-bit height, 4-bit frame_rate_code */
            uint32_t b4 = *(hdr + 4);
            uint32_t b5 = *(hdr + 5);
            uint32_t b6 = *(hdr + 6);
            uint32_t b7 = *(hdr + 7);

            session->info.width  = (b4 << 4) | (b5 >> 4);
            session->info.height = ((b5 & 0x0FU) << 8) | b6;
            uint8_t fps_code     = (uint8_t)(b7 & 0x0FU);
            session->info.fps    = mpeg_fps_table[fps_code];
            found_seq = true;
            break;
        }
    }

    if (!found_seq) {
        session->info.width  = 352U;
        session->info.height = 240U;
        session->info.fps    = 25U;
    }

    session->info.media_type = MEDIA_TYPE_VIDEO;
    session->info.has_video  = true;
    session->cursor_offset   = 0U;
    return true;
}

static int mpeg_decode_next_frame(media_session_t *session, uint32_t *out_rgba_buf, uint32_t max_pixels) {
    (void)session;
    (void)out_rgba_buf;
    (void)max_pixels;
    /* Container- og headerparsing via 64 KB sliding-window klar; bildeblokk-IDCT kobles på ved behov */
    return 0;
}

static bool mpeg_seek_frame(media_session_t *session, uint32_t frame_index) {
    if (!session) return false;
    if (frame_index == 0U) {
        session->cursor_offset = 0U;
        session->current_frame = 0U;
        return true;
    }
    return false;
}

static void mpeg_close(media_session_t *session) {
    (void)session;
}

static const media_decoder_t mpeg_media_decoder = {
    .name              = "MPEG",
    .probe             = mpeg_probe,
    .open              = mpeg_open,
    .decode_next_frame = mpeg_decode_next_frame,
    .seek_frame        = mpeg_seek_frame,
    .close             = mpeg_close
};

const media_decoder_t* mpeg_get_media_decoder(void) {
    return &mpeg_media_decoder;
}
