/* =======================================================================
 * COHAI-OS UNIFIED MULTIMEDIA & CODEC MANAGER (64 KB SLIDING-WINDOW STREAMING)
 * Fil: Kernel/Media/media_manager.c
 * DESCRIPTION: Samler all lyd- og videostøtte under ett stabilt grensesnitt,
 *              med automatisk formatgjenkjenning og strømming fra disk i en
 *              fast 64 KB gjenbrukbar buffer slik at gamle data avlastes.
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
static uint8_t                session_stream_bufs[MEDIA_STREAM_BUF_SIZE];

static bool mm_str_eq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

bool media_stream_read(media_session_t *session, uint32_t offset, void *dst, uint32_t len) {
    if (!session || !dst) return false;
    if (len == 0U) return true;
    if (offset > session->file_size || len > session->file_size - offset) return false;

    uint8_t *out = (uint8_t *)dst;

    /* Direkte fra full-buffer dersom en dekoder bruker det */
    if (session->file_data != NULL) {
        for (uint32_t i = 0; i < len; i++) {
            out[i] = session->file_data[offset + i];
        }
        return true;
    }

    if (!session->stream_buf || session->stream_buf_cap == 0U) return false;

    uint32_t copied = 0U;
    while (copied < len) {
        uint32_t cur_off = offset + copied;

        /* Sjekk om cur_off ligger i aktivt 64 KB sliding-window */
        if (cur_off >= session->stream_win_start &&
            cur_off < session->stream_win_start + session->stream_win_len) {
            uint32_t rel   = cur_off - session->stream_win_start;
            uint32_t avail = session->stream_win_len - rel;
            uint32_t take  = (len - copied < avail) ? (len - copied) : avail;
            for (uint32_t i = 0; i < take; i++) {
                out[copied + i] = session->stream_buf[rel + i];
            }
            copied += take;
continue;
}
/* Avlast gammelt vindu og last nytt 64 KB-vindu fra disken */
uint32_t to_read = session->file_size - cur_off;
if (to_read > session->stream_buf_cap) to_read = session->stream_buf_cap;
int got = disk_read_file_range(session->file_path, cur_off, session->stream_buf, to_read);
if (got <= 0) return false;
session->stream_win_start = cur_off;
session->stream_win_len   = (uint32_t)got;
}
return true;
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
if (free_slot == -1) {
    media_close(0);
    free_slot = 0;
}
int exact_size = file_size(path);
if (exact_size <= 64) return -6;
uint32_t total_bytes = (uint32_t)exact_size;
uint8_t *sbuf = &session_stream_bufs[0];
uint32_t initial_len = (total_bytes < MEDIA_STREAM_BUF_SIZE) ? total_bytes : MEDIA_STREAM_BUF_SIZE;
int got = disk_read_file_range(path, 0U, sbuf, initial_len);
if (got < 64) {
return -3;
}
const media_decoder_t *matched = NULL;
for (uint32_t d = 0; d < decoder_count; d++) {
if (decoders[d]->probe(sbuf, (uint32_t)got)) {
matched = decoders[d];
break;
}
}
if (!matched) {
if (out_info) {
int k = 0;
while (path[k] != '\0' && k < 15) {
out_info->format_name[k] = path[k];
k++;
}
out_info->format_name[k] = '\0';
out_info->width  = ((uint32_t)sbuf[0] << 24) | ((uint32_t)sbuf[1] << 16) | ((uint32_t)sbuf[2] << 8) | (uint32_t)sbuf[3];
out_info->height = ((uint32_t)sbuf[8] << 24) | ((uint32_t)sbuf[9] << 16) | ((uint32_t)sbuf[10] << 8) | (uint32_t)sbuf[11];
}
return -4;
}
media_session_t *s = &sessions[free_slot];
uint8_t *z = (uint8_t *)s;
for (uint32_t i = 0; i < sizeof(media_session_t); i++) *(z + i) = 0;
s->active           = true;
s->handle           = free_slot;
s->decoder          = matched;
s->file_data        = NULL;
s->file_size        = total_bytes;
s->file_pages       = 0;
s->stream_buf       = sbuf;
s->stream_buf_cap   = MEDIA_STREAM_BUF_SIZE;
s->stream_win_start = 0U;
s->stream_win_len   = (uint32_t)got;
s->cursor_offset    = 0;
s->current_frame    = 0;
int pi = 0;
while (path[pi] != '\0' && pi < 255) {
s->file_path[pi] = path[pi];
pi++;
}
s->file_path[pi] = '\0';
int n = 0;
while (matched->name && *(matched->name + n) != '\0' && n < 15) {
*(s->info.format_name + n) = *(matched->name + n);
n++;
}
*(s->info.format_name + n) = '\0';
if (!matched->open(s)) {
s->stream_buf = NULL;
s->active     = false;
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
s->stream_buf = NULL;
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
