/* =======================================================================
 * COHAI-OS UNIFIED MULTIMEDIA & CODEC MANAGER
 * Fil: Kernel/Media/media_manager.c
 * DESCRIPTION: Samler all lyd- og videostøtte under ett stabilt grensesnitt,
 *              med automatisk formatgjenkjenning og plugin-dekodere.
 * ======================================================================= */
#include "media_manager.h"
#include "media_internal.h"
#include "disk_manager.h"
#include "audio_manager.h"
#include "memory_manager.h"
#include <stddef.h>
#include <stdbool.h>

static int mm_status = 0;

static const media_decoder_t *decoders[MAX_MEDIA_DECODERS];
static uint32_t               decoder_count = 0;

static media_session_t        sessions[MAX_MEDIA_SESSIONS];

extern void vmm_frigjor_virtuelle_sider(void *start_vaddr, uint64_t antall_sider);

static bool mm_str_eq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

bool media_internal_register_decoder(const media_decoder_t *decoder) {
    if (!decoder || !decoder->probe || !decoder->open) return false;
    if (decoder_count >= MAX_MEDIA_DECODERS) return false;

    for (uint32_t i = 0; i < decoder_count; i++) {
        if (mm_str_eq(decoders[i]->name, decoder->name)) {
            decoders[i] = decoder;
            return true;
        }
    }

    decoders[decoder_count++] = decoder;
    return true;
}

void init_media_manager(void) {
    decoder_count = 0;
    for (uint32_t i = 0; i < MAX_MEDIA_SESSIONS; i++) {
        sessions[i].active = false;
        sessions[i].handle = (int)i;
    }

    /* Registrer innebygde video- og containerdekodere */
    media_internal_register_decoder(avi_get_media_decoder());
    media_internal_register_decoder(mpeg_get_media_decoder());
    media_internal_register_decoder(mp4_get_media_decoder());

    mm_status = 1;
}

int get_media_manager_status(void) {
    return mm_status;
}

int media_open(const char *path, media_info_t *out_info) {
    if (mm_status != 1 || !path) return -1;

    int free_slot = -1;
    for (int i = 0; i < MAX_MEDIA_SESSIONS; i++) {
        if (!sessions[i].active) {
            free_slot = i;
            break;
        }
    }
    if (free_slot == -1) return -2;

    int exact_size = file_size(path);
    if (exact_size <= 0 || exact_size > 10485760) return -6;

    uint32_t pages = 0;
    uint8_t *raw = disk_read_program_pages(path, &pages);
    if (!raw || pages == 0) return -3;
    uint32_t total_bytes = (uint32_t)exact_size;

    const media_decoder_t *matched = NULL;
    for (uint32_t d = 0; d < decoder_count; d++) {
        if (decoders[d]->probe(raw, total_bytes)) {
            matched = decoders[d];
            break;
        }
    }

    if (!matched) {
        if (out_info && total_bytes >= 12U) {
            out_info->width  = ((uint32_t)(*(raw + 0)) << 24) | ((uint32_t)(*(raw + 1)) << 16) | ((uint32_t)(*(raw + 2)) << 8) | (uint32_t)(*(raw + 3));
            out_info->height = ((uint32_t)(*(raw + 8)) << 24) | ((uint32_t)(*(raw + 9)) << 16) | ((uint32_t)(*(raw + 10)) << 8) | (uint32_t)(*(raw + 11));
        }
        vmm_frigjor_virtuelle_sider(raw, (uint64_t)pages);
        return -4; /* Ukjent / ikke-støttet medieformat */
    }

    media_session_t *s = &sessions[free_slot];
    uint8_t *z = (uint8_t *)s;
    for (uint32_t i = 0; i < sizeof(media_session_t); i++) *(z + i) = 0;

    s->active        = true;
    s->handle        = free_slot;
    s->decoder       = matched;
    s->file_data     = raw;
    s->file_size     = total_bytes;
    s->file_pages    = pages;
    s->cursor_offset = 0;
    s->current_frame = 0;

    int n = 0;
    while (matched->name && *(matched->name + n) != '\0' && n < 15) {
        *(s->info.format_name + n) = *(matched->name + n);
        n++;
    }
    *(s->info.format_name + n) = '\0';

    if (!matched->open(s)) {
        vmm_frigjor_virtuelle_sider(raw, (uint64_t)pages);
        s->active = false;
        return -5;
    }

    if (out_info) {
        *out_info = s->info;
    }

    return free_slot;
}

int media_read_next_frame(int handle, uint32_t *out_rgba_buf, uint32_t max_pixels) {
    if (handle < 0 || handle >= MAX_MEDIA_SESSIONS) return -1;
    media_session_t *s = &sessions[handle];
    if (!s->active || !s->decoder || !s->decoder->decode_next_frame) return -1;

    return s->decoder->decode_next_frame(s, out_rgba_buf, max_pixels);
}

int media_seek_frame(int handle, uint32_t frame_index) {
    if (handle < 0 || handle >= MAX_MEDIA_SESSIONS) return -1;
    media_session_t *s = &sessions[handle];
    if (!s->active || !s->decoder || !s->decoder->seek_frame) return -1;

    return s->decoder->seek_frame(s, frame_index) ? 0 : -2;
}

void media_close(int handle) {
    if (handle < 0 || handle >= MAX_MEDIA_SESSIONS) return;
    media_session_t *s = &sessions[handle];
    if (!s->active) return;

    if (s->decoder && s->decoder->close) {
        s->decoder->close(s);
    }
    if (s->file_data != NULL && s->file_pages > 0) {
        vmm_frigjor_virtuelle_sider(s->file_data, (uint64_t)s->file_pages);
    }
    s->active    = false;
    s->file_data = NULL;
}

bool media_play_audio(const char *path) {
    if (!path) return false;
    return audio_play_file(path);
}

void media_stop_all(void) {
    audio_stop();
    for (int i = 0; i < MAX_MEDIA_SESSIONS; i++) {
        if (sessions[i].active) {
            media_close(i);
        }
    }
}
