/* =======================================================================
 * FILE: Include/media_manager.h
 * DESCRIPTION: Offisiell og stabil multimedie-kontrakt for CohaiOS.
 *              Samler lyd- og videostøtte (AVI, MPG, MP4, WAV, MP3) bak
 *              ett felles grensesnitt for kjerne og brukerland.
 * ======================================================================= */
#ifndef MEDIA_MANAGER_H
#define MEDIA_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

#define MEDIA_TYPE_UNKNOWN  0U
#define MEDIA_TYPE_AUDIO    1U
#define MEDIA_TYPE_VIDEO    2U

typedef struct {
    uint32_t media_type;       /* MEDIA_TYPE_AUDIO eller MEDIA_TYPE_VIDEO */
    char     format_name[4 * 4]; /* F.eks. "AVI", "MPG", "MP4", "WAV" */
    uint32_t width;            /* Videobredde i piksler (0 for ren lyd) */
    uint32_t height;           /* Videohøyde i piksler (0 for ren lyd) */
    uint32_t fps;              /* Bilder per sekund (f.eks. 24, 25, 30) */
    uint32_t total_frames;     /* Totalt antall videorammer (hvis kjent) */
    uint32_t sample_rate;      /* Lyd-samplingsfrekvens (f.eks. 44100 Hz) */
    uint16_t channels;         /* Antall lydkanaler (1 = mono, 2 = stereo) */
    bool     has_audio;
    bool     has_video;
} media_info_t;

/* Oppstart og status */
void init_media_manager(void);
int  get_media_manager_status(void);

/* Åpne, spille av, lese videorammer og lukke mediefiler */
int  media_open(const char *path, media_info_t *out_info);
int  media_read_next_frame(int handle, uint32_t *out_rgba_buf, uint32_t max_pixels);
int  media_seek_frame(int handle, uint32_t frame_index);
void media_close(int handle);

/* Enkel ett-kall lydavspilling via media_manager */
bool media_play_audio(const char *path);
void media_stop_all(void);

#endif /* MEDIA_MANAGER_H */
