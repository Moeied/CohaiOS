/* =======================================================================
 * FILE: Programs/media_player/media_player.c
 * DESCRIPTION: "Cohai Media Player" (MEDIA.ELF)
 *              Utvidbar mediespiller med plugin-tabell (media_codec_handler_t)
 *              for fremtidige lyd- og videoformater i CohaiOS Ring 3.
 * ======================================================================= */

#include "libwidget.h"
#include "libgfx.h"
#include "libio.h"
#include "user_fs.h"
#include "user_media.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void  window_user_create(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel);
extern char  io_get_char(void);
extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

#define MP_WIN_X      120U
#define MP_WIN_Y      80U
#define MP_WIN_W      520U
#define MP_WIN_H      370U
#define MAX_PATH_LEN  128U

/* =======================================================================
 * 1. UTVIDBART DEKODER- / FORMAT-GRENSESNITT (Fremtidssikret plugin-modell)
 * ======================================================================= */
typedef enum {
    MP_STATE_IDLE = 0,
    MP_STATE_PLAYING,
    MP_STATE_PAUSED
} mp_play_state_t;

typedef struct {
    const char* ext;          /* Filendelse, f.eks. ".WAV", ".AVI" */
    const char* label;        /* Visningsnavn for formatet */
    uint32_t    media_type;   /* UMEDIA_TYPE_AUDIO eller UMEDIA_TYPE_VIDEO */
    bool      (*open_fn)(const char* path);
    void      (*step_fn)(void);
    void      (*stop_fn)(void);
} media_codec_handler_t;

/* Spillerens globale tilstand */
static mp_play_state_t              g_state          = MP_STATE_IDLE;
static const media_codec_handler_t* g_active_handler = NULL;
static char                         g_current_path[MAX_PATH_LEN];
static uint8_t                      g_volume         = 255U;

/* Videotilstand (for videobackend) */
static int           g_video_handle     = -1;
static umedia_info_t g_video_info;
static uint32_t*     g_video_buf        = NULL;
static uint32_t      g_video_max_pixels = 0U;
static uint32_t      g_frame_counter    = 0U;

/* GUI-kontroller */
static uint32_t cur_win_w     = MP_WIN_W;
static uint32_t cur_win_h     = MP_WIN_H;
static uint32_t btn_open_id   = 0U;
static uint32_t btn_play_id   = 0U;
static uint32_t btn_pause_id  = 0U;
static uint32_t btn_stop_id   = 0U;
static uint32_t btn_vdown_id  = 0U;
static uint32_t btn_vup_id    = 0U;

static uint32_t m_fil_id      = 0U;
static uint32_t m_avsp_id     = 0U;
static uint32_t m_om_id       = 0U;

static uint32_t mi_apne       = 0U;
static uint32_t mi_avslutt    = 0U;
static uint32_t mi_spill      = 0U;
static uint32_t mi_pause      = 0U;
static uint32_t mi_stopp      = 0U;
static uint32_t mi_vol_ned    = 0U;
static uint32_t mi_vol_opp    = 0U;
static uint32_t mi_om         = 0U;

static void sys_exit_process(int code) {
    asm volatile ("int $0x80" : : "a"(10ULL), "b"((uint64_t)(int64_t)code) : "memory");
    while (1) { asm volatile ("hlt"); }
}

static void str_copy(char* dst, const char* src, uint32_t max_len) {
    if (!dst || !src || max_len == 0U) return;
    uint32_t i = 0U;
    while (src[i] != '\0' && i + 1U < max_len) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void u32_to_hex(uint32_t val, char* buf) {
    const char* hex = "0123456789ABCDEF";
    for (int i = 7; i >= 0; i--) {
        buf[7 - i] = hex[(val >> (i * 4)) & 0xFU];
    }
    buf[7 + 1] = '\0';
}

static void uint_to_str(uint32_t val, char* buf) {
    if (val == 0U) {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }
    char tmp[16];
    int idx = 0;
    while (val > 0U && idx < 15) {
        tmp[idx++] = (char)('0' + (val % 10U));
        val /= 10U;
    }
    int out = 0;
    while (idx > 0) {
        buf[out++] = tmp[--idx];
    }
    buf[out] = '\0';
}

static bool ends_with_ci(const char* str, const char* suffix) {
    if (!str || !suffix) return false;
    int slen = 0, suflen = 0;
    while (str[slen] != '\0') slen++;
    while (suffix[suflen] != '\0') suflen++;
    if (slen < suflen) return false;
    for (int i = 0; i < suflen; i++) {
        char a = str[slen - suflen + i];
        char b = suffix[i];
        if (a >= 'a' && a <= 'z') a = (char)(a - 'a' + 'A');
        if (b >= 'a' && b <= 'z') b = (char)(b - 'a' + 'A');
        if (a != b) return false;
    }
    return true;
}

static uint32_t mp_get_toolbar_y(void) {
    uint32_t top = 28U, bottom = 0U;
    widget_user_get_client_bounds(&top, &bottom);
    if (top < 28U) top = 28U;
    return top + 4U;
}

static void mp_update_status_panel(const char* extra_note) {
    widget_textbox_clear();
    widget_textbox_print("=== COHAI MEDIA PLAYER (Utvidbar kjerne) ===\n");
    widget_textbox_print("Fil: ");
    widget_textbox_print(g_current_path[0] ? g_current_path : "(Ingen fil valgt - klikk 'Aapne')");
    widget_textbox_print("\nStatus: ");
    if (g_state == MP_STATE_PLAYING) widget_textbox_print("[SPILLER]");
    else if (g_state == MP_STATE_PAUSED) widget_textbox_print("[PAUSE]");
    else widget_textbox_print("[STOPPET / KLAR]");

    if (g_active_handler != NULL) {
        widget_textbox_print(" | Format: ");
        widget_textbox_print(g_active_handler->label);
    }

    char vbuf[8];
    uint32_t pct = ((uint32_t)g_volume * 100U) / 255U;
    uint_to_str(pct, vbuf);
    widget_textbox_print(" | Volum: ");
    widget_textbox_print(vbuf);
    widget_textbox_print("%\n");

    if (extra_note && *extra_note != '\0') {
        widget_textbox_print(extra_note);
        widget_textbox_print("\n");
    } else {
        widget_textbox_print("Snarveier: O=Aapne | Space=Pause | S=Stopp | +/-=Volum\n");
    }
    io_refresh_screen();
}

/* =======================================================================
 * 2. INNEBYGDE FORMAT-HANDLERE (Lyd & Video)
 *    Nye formater i fremtiden legges enkelt til her og i g_handlers[]!
 * ======================================================================= */

static bool audio_backend_open(const char* path) {
    umedia_stop_audio();
    umedia_set_volume(g_volume, g_volume);
    return umedia_play_audio(path);
}

static void audio_backend_step(void) {
    /* Maskinvare-DMA/AC97 spiller asynkront i kjernen */
}

static void audio_backend_stop(void) {
    umedia_stop_audio();
}

static void video_backend_stop(void) {
    if (g_video_handle >= 0) {
        umedia_close(g_video_handle);
        g_video_handle = -1;
    }
    window_user_blit_canvas(0U, 0U, 0U, 0U, NULL);
    if (g_video_buf != NULL) {
        free(g_video_buf);
        g_video_buf = NULL;
    }
    g_video_max_pixels = 0U;
    g_frame_counter    = 0U;
}

static int g_last_media_err = 0;

static bool video_backend_open(const char* path) {
    video_backend_stop();
    g_last_media_err = 0;

    uint8_t* z = (uint8_t*)&g_video_info;
    for (uint32_t i = 0U; i < sizeof(umedia_info_t); i++) z[i] = 0U;

    int h = umedia_open(path, &g_video_info);
    if (h < 0) {
        g_last_media_err = h;
        return false;
    }

    uint32_t pixels = g_video_info.width * g_video_info.height;
    if (pixels == 0U || pixels > (640U * 480U)) {
        umedia_close(h);
        return false;
    }

    g_video_buf = (uint32_t*)malloc(pixels * 4U);
    if (g_video_buf == NULL) {
        umedia_close(h);
        return false;
    }

    g_video_handle     = h;
    g_video_max_pixels = pixels;
    g_frame_counter    = 0U;
    return true;
}

static void video_backend_step(void) {
    if (g_video_handle < 0 || g_video_buf == NULL) return;

    if (g_frame_counter == 0U) {
        /* La window_manager tegne ferdig vindusramme og statuspanel for forste bilde */
        io_refresh_screen();
    }

    int res = umedia_read_next_frame(g_video_handle, g_video_buf, g_video_max_pixels);
    if (res == 1) {
        g_frame_counter++;
        uint32_t tb_y      = mp_get_toolbar_y();
        uint32_t stage_y   = tb_y + 34U;
        uint32_t stage_h   = (cur_win_h > stage_y + 112U) ? (cur_win_h - stage_y - 112U) : 140U;
        uint32_t stage_w   = (cur_win_w > 24U) ? (cur_win_w - 24U) : 200U;

        uint32_t vw = g_video_info.width;
        uint32_t vh = g_video_info.height;
        if (vw > stage_w) vw = stage_w;
        if (vh > stage_h) vh = stage_h;

        uint32_t rel_x = 12U + (stage_w - vw) / 2U;
        uint32_t rel_y = stage_y + (stage_h - vh) / 2U;

        window_user_blit_canvas(rel_x, rel_y, vw, vh, g_video_buf);
        io_refresh_screen();

        uint32_t fps = (g_video_info.fps > 0U && g_video_info.fps <= 60U) ? g_video_info.fps : 15U;
        uint64_t wait_cycles = (1000000ULL / (uint64_t)fps);
        uint32_t lo1, hi1, lo2, hi2;
        asm volatile("rdtsc" : "=a"(lo1), "=d"(hi1));
        uint64_t start_tsc = ((uint64_t)hi1 << 32) | lo1;
        while (1) {
            asm volatile("rdtsc" : "=a"(lo2), "=d"(hi2));
            uint64_t now_tsc = ((uint64_t)hi2 << 32) | lo2;
            if (now_tsc - start_tsc >= wait_cycles) break;
            asm volatile("pause");
        }
    } else {
        video_backend_stop();
        io_refresh_screen();
        g_state = MP_STATE_IDLE;
        mp_update_status_panel("Videoavspilling fullfort.");
    }
}

/* Sentral tabell over støttede medieformater (utvidbar med nye formater) */
static const media_codec_handler_t g_handlers[6] = {
    { ".WAV",  "PCM Wave Audio",      UMEDIA_TYPE_AUDIO, audio_backend_open, audio_backend_step, audio_backend_stop },
    { ".MP3",  "MPEG Layer-3 Audio",  UMEDIA_TYPE_AUDIO, audio_backend_open, audio_backend_step, audio_backend_stop },
    { ".AVI",  "AVI Video Stream",    UMEDIA_TYPE_VIDEO, video_backend_open, video_backend_step, video_backend_stop },
    { ".MPG",  "MPEG-1/2 Video",      UMEDIA_TYPE_VIDEO, video_backend_open, video_backend_step, video_backend_stop },
    { ".MPEG", "MPEG Video Stream",   UMEDIA_TYPE_VIDEO, video_backend_open, video_backend_step, video_backend_stop },
    { ".MP4",  "MPEG-4 Video",        UMEDIA_TYPE_VIDEO, video_backend_open, video_backend_step, video_backend_stop }
};

#define NUM_HANDLERS 6U

static const media_codec_handler_t* mp_find_handler(const char* path) {
    for (uint32_t i = 0U; i < NUM_HANDLERS; i++) {
        if (ends_with_ci(path, g_handlers[i].ext)) {
            return &g_handlers[i];
        }
    }
    return NULL;
}

/* =======================================================================
 * 3. TRANSPORTKONTROLL (Spill, Pause, Stopp, Volum, Åpne fil)
 * ======================================================================= */
static void mp_stop_playback(void) {
    if (g_active_handler != NULL && g_active_handler->stop_fn != NULL) {
        g_active_handler->stop_fn();
}
umedia_stop_audio();
video_backend_stop();
g_state = MP_STATE_IDLE;
mp_update_status_panel("Avspilling stoppet.");
}
static void mp_open_and_play(const char* path) {
if (!path || *path == '\0') return;
mp_stop_playback();
str_copy(g_current_path, path, MAX_PATH_LEN);
const media_codec_handler_t* h = mp_find_handler(path);
if (h == NULL) {
g_active_handler = NULL;
mp_update_status_panel("Ustottet filformat! (Stotter .WAV, .MP3, .AVI, .MPG, .MP4)");
return;
}
g_active_handler = h;
if (h->open_fn(path)) {
g_state = MP_STATE_PLAYING;
mp_update_status_panel("Spiller av mediefil...");
if (h->step_fn != NULL) h->step_fn();
} else {
g_state = MP_STATE_IDLE;
{
            char ebuf[15 + 1];
            int code = (g_last_media_err < 0) ? -g_last_media_err : 99;
            uint_to_str((uint32_t)code, ebuf);
            widget_textbox_clear();
            widget_textbox_print("Kunne ikke apne video (feilkode -");
            widget_textbox_print(ebuf);
            widget_textbox_print("): ");
            widget_textbox_print(g_current_path);
                        char h1[8 + 1], h2[8 + 1];
            u32_to_hex(g_video_info.width, h1);
            u32_to_hex(g_video_info.height, h2);
            widget_textbox_print("\nSti i kjerne: ["); widget_textbox_print(g_video_info.format_name); widget_textbox_print("]");
            widget_textbox_print("\nHeader: 0x"); widget_textbox_print(h1);
            widget_textbox_print(" / 0x"); widget_textbox_print(h2);
            widget_textbox_print("\n(-3=VMM/disk, -4=ukjent format, -5=kodek, -6=storrelse)\n");
            io_refresh_screen();
        }
}
}
static void mp_toggle_pause(void) {
if (g_active_handler == NULL) return;
if (g_state == MP_STATE_PLAYING) {
g_state = MP_STATE_PAUSED;
if (g_active_handler->media_type == UMEDIA_TYPE_AUDIO) {
umedia_set_volume(0U, 0U);
}
mp_update_status_panel("Satt paa pause.");
} else if (g_state == MP_STATE_PAUSED) {
g_state = MP_STATE_PLAYING;
if (g_active_handler->media_type == UMEDIA_TYPE_AUDIO) {
umedia_set_volume(g_volume, g_volume);
}
mp_update_status_panel("Gjenopptok avspilling.");
}
}
static void mp_adjust_volume(int delta) {
int nv = (int)g_volume + delta;
if (nv < 0) nv = 0;
if (nv > 255) nv = 255;
g_volume = (uint8_t)nv;
if (g_state != MP_STATE_PAUSED) {
umedia_set_volume(g_volume, g_volume);
}
mp_update_status_panel(NULL);
}
static void mp_apply_layout(uint32_t win_w, uint32_t win_h) {
if (win_w < 360U) win_w = 360U;
if (win_h < 250U) win_h = 250U;
cur_win_w = win_w;
cur_win_h = win_h;
uint32_t tb_y = mp_get_toolbar_y();
widget_user_set_bounds(btn_open_id,  10U,  tb_y, 68U, 26U);
widget_user_set_bounds(btn_play_id,  84U,  tb_y, 64U, 26U);
widget_user_set_bounds(btn_pause_id, 154U, tb_y, 64U, 26U);
widget_user_set_bounds(btn_stop_id,  224U, tb_y, 64U, 26U);
widget_user_set_bounds(btn_vdown_id, 298U, tb_y, 58U, 26U);
widget_user_set_bounds(btn_vup_id,   362U, tb_y, 58U, 26U);
uint32_t info_h = 96U;
uint32_t info_y = (win_h > info_h + 10U) ? (win_h - info_h - 10U) : (tb_y + 120U);
uint32_t info_w = (win_w > 20U) ? (win_w - 20U) : 320U;
widget_user_set_bounds(0U, 10U, info_y, info_w, info_h);
io_refresh_screen();
}
static void mp_init_menubar(void) {
widget_user_attach_menubar(0x00241B2F, 0x00F3E8FF);
m_fil_id  = widget_user_menubar_add_menu("Fil");
m_avsp_id = widget_user_menubar_add_menu("Avspilling");
m_om_id   = widget_user_menubar_add_menu("Om");
mi_apne    = widget_user_menubar_add_item(m_fil_id, "Aapne mediefil...");
mi_avslutt = widget_user_menubar_add_item(m_fil_id, "Avslutt");
mi_spill   = widget_user_menubar_add_item(m_avsp_id, "Spill / Start paa nytt");
mi_pause   = widget_user_menubar_add_item(m_avsp_id, "Pause / Fortsett");
mi_stopp   = widget_user_menubar_add_item(m_avsp_id, "Stopp");
mi_vol_opp = widget_user_menubar_add_item(m_avsp_id, "Volum +");
mi_vol_ned = widget_user_menubar_add_item(m_avsp_id, "Volum -");
mi_om      = widget_user_menubar_add_item(m_om_id, "Om Cohai Media Player");
}
void main(void) {
g_current_path[0] = '\0';
window_user_create(MP_WIN_X, MP_WIN_Y, MP_WIN_W, MP_WIN_H, 0x0016131D, "Cohai Media Player");
mp_init_menubar();
uint32_t tb_y = mp_get_toolbar_y();
btn_open_id  = widget_user_add_button(10,  tb_y, 68, 26, 0x006A1B9A, "Aapne");
btn_play_id  = widget_user_add_button(84,  tb_y, 64, 26, 0x002E7D32, "Spill");
btn_pause_id = widget_user_add_button(154, tb_y, 64, 26, 0x00EF6C00, "Pause");
btn_stop_id  = widget_user_add_button(224, tb_y, 64, 26, 0x00C62828, "Stopp");
btn_vdown_id = widget_user_add_button(298, tb_y, 58, 26, 0x00374151, "Vol -");
btn_vup_id   = widget_user_add_button(362, tb_y, 58, 26, 0x00374151, "Vol +");
widget_user_add_textbox(10, MP_WIN_H - 106U, MP_WIN_W - 20U, 96U, "");
mp_apply_layout(MP_WIN_W, MP_WIN_H);
mp_update_status_panel("Klar! Klikk 'Aapne' for aa velge lyd- eller videofil.");
while (1) {
io_update_input();
int32_t wheel = io_get_mouse_wheel();
if (wheel != 0) {
mp_adjust_volume((wheel > 0) ? 16 : -16);
}
uint32_t win_w = 0U, win_h = 0U;
widget_user_get_window_size(&win_w, &win_h);
if (win_w > 0U && win_h > 0U && (win_w != cur_win_w || win_h != cur_win_h)) {
mp_apply_layout(win_w, win_h);
}
uint32_t ev_id = 0U;
uint32_t ev = widget_user_poll_event(&ev_id);
if (ev == WIDGET_EVENT_MENU_CLICK) {
if (ev_id == mi_apne) {
widget_user_show_filedialog("Aapne mediefil", "/Sounds", "", false);
} else if (ev_id == mi_avslutt) {
mp_stop_playback();
sys_exit_process(0);
} else if (ev_id == mi_spill) {
if (g_current_path[0] != '\0') mp_open_and_play(g_current_path);
else widget_user_show_filedialog("Aapne mediefil", "/Sounds", "", false);
} else if (ev_id == mi_pause) {
mp_toggle_pause();
} else if (ev_id == mi_stopp) {
mp_stop_playback();
} else if (ev_id == mi_vol_opp) {
mp_adjust_volume(20);
} else if (ev_id == mi_vol_ned) {
mp_adjust_volume(-20);
} else if (ev_id == mi_om) {
widget_user_dialog_custom("Om Cohai Media Player",
"Cohai Media Player v1.0 (Utvidbar)\nStotter: WAV, MP3, AVI, MPG, MP4\nKlar for nye dekodere i fremtiden!",
0, "Lukk", 0x006A1B9A, NULL, 0, NULL, 0);
}
} else if (ev == WIDGET_EVENT_BUTTON_CLICK) {
if (ev_id == btn_open_id) {
widget_user_show_filedialog("Aapne mediefil", "/Sounds", "", false);
} else if (ev_id == btn_play_id) {
if (g_state == MP_STATE_PAUSED) mp_toggle_pause();
else if (g_current_path[0] != '\0') mp_open_and_play(g_current_path);
else widget_user_show_filedialog("Aapne mediefil", "/Sounds", "", false);
} else if (ev_id == btn_pause_id) {
mp_toggle_pause();
} else if (ev_id == btn_stop_id) {
mp_stop_playback();
} else if (ev_id == btn_vdown_id) {
mp_adjust_volume(-20);
} else if (ev_id == btn_vup_id) {
mp_adjust_volume(20);
}
} else if (ev == WIDGET_EVENT_FILEDIALOG_OK) {
char chosen[MAX_PATH_LEN];
if (widget_user_filedialog_get_path(chosen, sizeof(chosen)) > 0) {
mp_open_and_play(chosen);
}
}
if (io_has_new_key()) {
char c = io_get_char();
if (c == 'o' || c == 'O') {
widget_user_show_filedialog("Aapne mediefil", "/Sounds", "", false);
} else if (c == ' ') {
mp_toggle_pause();
} else if (c == 's' || c == 'S') {
mp_stop_playback();
} else if (c == '+' || c == '=') {
mp_adjust_volume(20);
} else if (c == '-') {
mp_adjust_volume(-20);
}
}
if (g_state == MP_STATE_PLAYING && g_active_handler != NULL && g_active_handler->step_fn != NULL) {
g_active_handler->step_fn();
}
}
}
