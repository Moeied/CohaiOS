/* =======================================================================
 * FILE: Include/user_media.h
 * DESCRIPTION: Generelt brukerland-API (libumedia.a) for lyd og video
 *              i CohaiOS. Tilgjengelig for alle applikasjoner.
 * ======================================================================= */
#ifndef USER_MEDIA_H
#define USER_MEDIA_H

#include <stdint.h>
#include <stdbool.h>

#define UMEDIA_TYPE_UNKNOWN  0U
#define UMEDIA_TYPE_AUDIO    1U
#define UMEDIA_TYPE_VIDEO    2U

typedef struct {
    uint32_t media_type;
    char     format_name[4 * 4];
    uint32_t width;
    uint32_t height;
    uint32_t fps;
    uint32_t total_frames;
    uint32_t sample_rate;
    uint16_t channels;
    bool     has_audio;
    bool     has_video;
} umedia_info_t;

/* Åpne, dekode videorammer og lukke mediefiler (AVI, MPG, MP4, ...) */
int  umedia_open(const char* path, umedia_info_t* out_info);
int  umedia_read_next_frame(int handle, uint32_t* out_rgba_buf, uint32_t max_pixels);
void umedia_close(int handle);

/* Lydkontroll for alle brukerprogrammer */
bool umedia_play_audio(const char* path);
void umedia_stop_audio(void);
void umedia_set_volume(uint8_t left, uint8_t right);

#endif /* USER_MEDIA_H */
