/* =======================================================================
 * FILE: Kernel/Media/media_internal.h
 * DESCRIPTION: Privat internt dekoder- og container-grensesnitt kun for
 *              moduler inne i Kernel/Media/ og Kernel/Media/Decoders/.
 * ======================================================================= */
#ifndef MEDIA_INTERNAL_H
#define MEDIA_INTERNAL_H

#include <stdint.h>
#include <stdbool.h>
#include "media_manager.h"

#define MAX_MEDIA_DECODERS 12
#define MAX_MEDIA_SESSIONS 8
#define MEDIA_STREAM_BUF_SIZE 65536U

struct media_decoder;

typedef struct {
    bool                        active;
    int                         handle;
    const struct media_decoder *decoder;
    char                        file_path[256];
    uint8_t                    *file_data;
    uint32_t                    file_size;
    uint32_t                    file_pages;
    uint8_t                    *stream_buf;
    uint32_t                    stream_buf_cap;
    uint32_t                    stream_win_start;
    uint32_t                    stream_win_len;
    uint32_t                    cursor_offset;
    uint32_t                    current_frame;
    media_info_t                info;
    void                       *decoder_ctx; /* Formatspesifikk tilstand */
} media_session_t;

typedef struct media_decoder {
    const char *name; /* "AVI", "MPEG", "MP4", ... */

    /* Sjekker om filheaderen tilhører dette formatet */
    bool (*probe)(const uint8_t *header, uint32_t size);

    /* Parser headere og klargjør sesjonen */
    bool (*open)(media_session_t *session);

    /* Dekoder neste videoramme til 32-bit ARGB/RGBA-pikselbuffer.
     * Returnerer: 1 = ny ramme klar, 0 = slutt på fil (EOF), -1 = feil */
    int  (*decode_next_frame)(media_session_t *session, uint32_t *out_rgba_buf, uint32_t max_pixels);

    /* Spoler til angitt rammeindeks */
    bool (*seek_frame)(media_session_t *session, uint32_t frame_index);

    /* Frigjør formatspesifikk tilstand */
    void (*close)(media_session_t *session);
} media_decoder_t;

/* Leser bytes fra 64 KB sliding-window strømmebuffer (avlastes automatisk) */
bool media_stream_read(media_session_t *session, uint32_t offset, void *dst, uint32_t len);

/* Registrerer en dekoder-plugin hos media_manager */
bool media_internal_register_decoder(const media_decoder_t *decoder);

/* Dekodere i Kernel/Media/Decoders/ */
const media_decoder_t* avi_get_media_decoder(void);
const media_decoder_t* mpeg_get_media_decoder(void);
const media_decoder_t* mp4_get_media_decoder(void);

#endif /* MEDIA_INTERNAL_H */
