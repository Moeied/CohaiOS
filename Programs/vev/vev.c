/* =======================================================================
 * FILE: Programs/vev/vev.c
 * DESCRIPTION: Vev Nettleser - Tynn, CFG-styrt GUI-applikasjonsramme.
 * ======================================================================= */

#include "libwidget.h"
#include "libgfx.h"
#include "libimg.h"
#include "shared_api.h"
#include "user_fs.h"
#include "user_net.h"
#include "user_dl.h"
#include "vev_engine.h"
#include "mouse_cursor.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern volatile shared_bridge_t *boot_api_bridge;
extern void  window_user_create(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel);
extern void  io_refresh_screen(void);
extern void  io_update_input(void);
extern int   io_has_new_key(void);
extern char  io_get_char(void);
extern void* malloc(size_t bytes);
extern void  free(void* ptr);

enum {
    VEV_WIN_X          = 50U,
    VEV_WIN_Y          = 30U,
    VEV_WIN_W          = 720U,
    VEV_WIN_H          = 460U,
    VEV_MIN_WIN_W      = 460U,
    VEV_MIN_WIN_H      = 280U,

    UI_MARGIN_X        = 10U,
    TOOLBAR_Y          = 30U,
    TOOLBAR_BTN_H      = 26U,
    TOOLBAR_BTN_GAP    = 5U,
    ADDR_BAR_Y         = 60U,
    ADDR_BAR_H         = 26U,
    CONTENT_Y          = 92U,
    STATUS_BAR_H       = 22U,

    ICON_DRAW_SIZE     = 18U,
    CURSOR_MAX_SIZE    = 24U,
    MAX_HISTORY        = 24,
    MAX_LINK_URL       = VEV_ENG_MAX_URL_LEN,
    MAX_STATUS_LEN     = VEV_ENG_MAX_STATUS_LEN,
    KEY_ESC            = 27
};

#define VEV_COLOR_BG          0x00181C24U
#define VEV_COLOR_BTN_DEFAULT 0x002E3440U
#define VEV_COLOR_BTN_SCROLL  0x0037474FU
#define VEV_COLOR_ADDR_BG     0x00232936U
#define VEV_COLOR_BTN_GO      0x001565C0U
#define VEV_COLOR_PROGRESS    0x002196F3U

typedef struct {
    char cursor_dir[128];
    char icon_dir[128];
    char cursor_default[64];
    char cursor_link[64];
    char cursor_text[64];
    char icon_back[64];
    char icon_forward[64];
    char icon_home[64];
    char homepage[256];
} vev_config_t;

typedef struct {
    bool     loaded;
    uint32_t w;
    uint32_t h;
    uint32_t pixels[CURSOR_MAX_SIZE * CURSOR_MAX_SIZE];
} vev_scaled_sprite_t;

static vev_engine_api_t*   g_engine = NULL;
static libimg_interface_t  g_img_storage;
static libimg_interface_t* g_img    = NULL;
static vev_config_t        g_cfg;

static vev_scaled_sprite_t g_ico_back;
static vev_scaled_sprite_t g_ico_forward;
static vev_scaled_sprite_t g_ico_home;

static vev_scaled_sprite_t g_cur_normal;
static vev_scaled_sprite_t g_cur_hand;
static vev_scaled_sprite_t g_cur_text;

static uint32_t btn_back_id    = 0U;
static uint32_t btn_forward_id = 0U;
static uint32_t btn_home_id    = 0U;
static uint32_t btn_reload_id  = 0U;
static uint32_t btn_up_id      = 0U;
static uint32_t btn_down_id    = 0U;
static uint32_t prog_bar_id    = 0U;
static uint32_t btn_addr_id    = 0U;
static uint32_t btn_go_id      = 0U;
static uint32_t lbl_status_id  = 0U;

static uint32_t cur_win_w = VEV_WIN_W;
static uint32_t cur_win_h = VEV_WIN_H;

static uint32_t btn_back_x    = 10U;
static uint32_t btn_forward_x = 52U;
static uint32_t btn_home_x    = 94U;
static uint32_t addr_bar_w    = 638U;

static char     current_url[MAX_LINK_URL];
static char     last_status[MAX_STATUS_LEN];
static char     addr_display[MAX_LINK_URL + 32U];
static char     input_url[MAX_LINK_URL];
static uint32_t input_len       = 0U;
static bool     typing_url      = false;
static bool     typing_link_num = false;

static char     history_stack[MAX_HISTORY][MAX_LINK_URL];
static int32_t  history_count = 0;
static int32_t  history_idx   = -1;

static uint32_t scroll_line   = 0U;
static uint32_t total_lines   = 1U;
static uint32_t visible_lines = 16U;

static uint32_t g_active_cursor_mode = 99U;

static void vev_strcpy(char* dst, const char* src, uint32_t cap) {
    if (!dst || cap == 0U) return;
    uint32_t i = 0U;
    if (src) {
        while (src[i] != '\0' && (i + 1U) < cap) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static void vev_strcat(char* dst, const char* src, uint32_t cap) {
    if (!dst || !src || cap == 0U) return;
    uint32_t d = 0U;
    while (dst[d] != '\0') d++;
    uint32_t i = 0U;
    while (src[i] != '\0' && (d + i + 1U) < cap) {
        dst[d + i] = src[i];
        i++;
    }
    dst[d + i] = '\0';
}

static bool vev_streq(const char* a, const char* b) {
    uint32_t i = 0U;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return false;
        i++;
    }
    return a[i] == b[i];
}

static bool vev_is_printable(unsigned char c) {
    return (c >= 32U && c <= 126U);
}

static int32_t host_http_request(const char* url, uint8_t* out_buf, uint32_t max_len, uint32_t* out_len) {
    int32_t rc = unet_http_get(url, out_buf, max_len);
    if (out_len) *out_len = (rc > 0) ? (uint32_t)rc : 0U;
    return rc;
}

static int32_t host_http_fetch(const char* url) {
    return unet_http_fetch(url);
}

static int32_t host_http_read_staged(uint8_t* out_buf, uint32_t buf_cap) {
    return unet_http_read_staged(out_buf, buf_cap);
}

static uint32_t host_get_file_size(const char* path) {
    int32_t s = ufs_file_size(path);
    return (s > 0) ? (uint32_t)s : 0U;
}

static uint8_t* host_read_file(const char* path) {
    int32_t s = ufs_file_size(path);
    if (s <= 0) return NULL;
    uint8_t* buf = (uint8_t*)malloc((uint32_t)s + 1U);
    if (!buf) return NULL;
    int32_t got = ufs_read_file(path, buf, (uint32_t)s);
    if (got <= 0) {
        free(buf);
        return NULL;
    }
    buf[got] = 0U;
    return buf;
}

static void host_get_win_origin(uint32_t* out_x, uint32_t* out_y) {
    if (out_x) *out_x = boot_api_bridge ? boot_api_bridge->io.win_alloc_x : 0U;
    if (out_y) *out_y = boot_api_bridge ? boot_api_bridge->io.win_alloc_y : 0U;
}

static vev_host_services_t g_host_services;

static void vev_init_host_services(void) {
    g_host_services.abi_version          = VEV_ENGINE_ABI_VERSION;
    g_host_services.malloc_fn            = malloc;
    g_host_services.free_fn              = free;
    g_host_services.get_file_size_fn     = host_get_file_size;
    g_host_services.read_file_fn         = host_read_file;
    g_host_services.http_request_fn      = host_http_request;
    g_host_services.http_fetch_fn        = host_http_fetch;
    g_host_services.http_read_staged_fn  = host_http_read_staged;
    g_host_services.textbox_clear_fn     = widget_textbox_clear;
    g_host_services.textbox_print_fn     = widget_textbox_print;
    g_host_services.textbox_put_char_fn  = widget_textbox_put_char;
    g_host_services.textbox_set_color_fn = NULL;
    g_host_services.textbox_set_scale_fn = NULL;
    g_host_services.widget_set_bounds_fn = widget_user_set_bounds;
    g_host_services.get_win_origin_fn    = host_get_win_origin;
    g_host_services.refresh_screen_fn    = io_refresh_screen;
    g_host_services.dl_open_fn           = user_dl_open;
    g_host_services.dl_close_fn          = user_dl_close;
}

static void vev_load_config(void) {
    vev_strcpy(g_cfg.cursor_dir,     "/Icons/vev/mouse_cursors", sizeof(g_cfg.cursor_dir));
    vev_strcpy(g_cfg.icon_dir,       "/Icons/vev/program_icons", sizeof(g_cfg.icon_dir));
    vev_strcpy(g_cfg.cursor_default, "normal.png",               sizeof(g_cfg.cursor_default));
    vev_strcpy(g_cfg.cursor_link,    "hand.png",                 sizeof(g_cfg.cursor_link));
    vev_strcpy(g_cfg.cursor_text,    "text.png",                 sizeof(g_cfg.cursor_text));
    vev_strcpy(g_cfg.icon_back,      "back.png",                 sizeof(g_cfg.icon_back));
    vev_strcpy(g_cfg.icon_forward,   "forward.png",              sizeof(g_cfg.icon_forward));
    vev_strcpy(g_cfg.icon_home,      "home.png",                 sizeof(g_cfg.icon_home));
    vev_strcpy(g_cfg.homepage,       "vev://start",              sizeof(g_cfg.homepage));

    const char* cfg_path = "/System/VEV.CFG";
    int32_t sz = ufs_file_size(cfg_path);
    if (sz <= 0) {
        cfg_path = "/Programs/VEV.CFG";
        sz = ufs_file_size(cfg_path);
    }
    if (sz <= 0) return;

    uint8_t* raw = (uint8_t*)malloc((uint32_t)sz + 1U);
    if (!raw) return;
    int32_t got = ufs_read_file(cfg_path, raw, (uint32_t)sz);
    if (got <= 0) { free(raw); return; }
    raw[got] = 0U;

    uint32_t pos = 0U;
    uint32_t len = (uint32_t)got;
    while (pos < len) {
        while (pos < len && (raw[pos] == ' ' || raw[pos] == '\t' || raw[pos] == '\r' || raw[pos] == '\n')) pos++;
        if (pos >= len) break;
        if (raw[pos] == '#') {
            while (pos < len && raw[pos] != '\n') pos++;
            continue;
        }
        char key[64];
        uint32_t kk = 0U;
        while (pos < len && raw[pos] != '=' && raw[pos] != '\n' && raw[pos] != '\r') {
            if (raw[pos] != ' ' && raw[pos] != '\t' && kk + 1U < sizeof(key)) {
                key[kk++] = (char)raw[pos];
            }
            pos++;
        }
        key[kk] = '\0';
        if (pos < len && raw[pos] == '=') pos++;
        while (pos < len && (raw[pos] == ' ' || raw[pos] == '\t')) pos++;

        char val[192];
        uint32_t vk = 0U;
        while (pos < len && raw[pos] != '\r' && raw[pos] != '\n') {
            if (vk + 1U < sizeof(val)) val[vk++] = (char)raw[pos];
            pos++;
        }
        while (vk > 0U && (val[vk - 1U] == ' ' || val[vk - 1U] == '\t')) vk--;
        val[vk] = '\0';

        if (vev_streq(key, "cursor_dir"))          vev_strcpy(g_cfg.cursor_dir, val, sizeof(g_cfg.cursor_dir));
        else if (vev_streq(key, "icon_dir"))       vev_strcpy(g_cfg.icon_dir, val, sizeof(g_cfg.icon_dir));
        else if (vev_streq(key, "cursor_default")) vev_strcpy(g_cfg.cursor_default, val, sizeof(g_cfg.cursor_default));
        else if (vev_streq(key, "cursor_link"))    vev_strcpy(g_cfg.cursor_link, val, sizeof(g_cfg.cursor_link));
        else if (vev_streq(key, "cursor_text"))    vev_strcpy(g_cfg.cursor_text, val, sizeof(g_cfg.cursor_text));
else if (vev_streq(key, "icon_back"))      vev_strcpy(g_cfg.icon_back, val, sizeof(g_cfg.icon_back));
else if (vev_streq(key, "icon_forward"))   vev_strcpy(g_cfg.icon_forward, val, sizeof(g_cfg.icon_forward));
else if (vev_streq(key, "icon_home"))      vev_strcpy(g_cfg.icon_home, val, sizeof(g_cfg.icon_home));
else if (vev_streq(key, "homepage"))       vev_strcpy(g_cfg.homepage, val, sizeof(g_cfg.homepage));
}
free(raw);
}

static void* img_alloc_cb(uint64_t bytes) { return malloc((size_t)bytes); }
static void  img_free_cb(void* ptr)       { free(ptr); }

static void vev_load_scaled_sprite(const char* dir,
                                   const char* filename,
                                   uint32_t target_w,
                                   uint32_t target_h,
                                   vev_scaled_sprite_t* out_sprite) {
    if (!out_sprite) return;
    out_sprite->loaded = false;
    if (!g_img || !g_img->decode_auto || !dir || !filename || filename[0] == '\0') return;
    if (target_w == 0U || target_h == 0U || target_w > CURSOR_MAX_SIZE || target_h > CURSOR_MAX_SIZE) return;

    char full_path[320U];
    vev_strcpy(full_path, dir, sizeof(full_path));
    uint32_t dlen = 0U;
    while (full_path[dlen] != '\0') dlen++;
    if (dlen > 0U && full_path[dlen - 1U] != '/') {
        vev_strcat(full_path, "/", sizeof(full_path));
    }
    vev_strcat(full_path, filename, sizeof(full_path));

    int32_t sz = ufs_file_size(full_path);
    if (sz <= 0) return;

    uint8_t* raw = (uint8_t*)malloc((uint32_t)sz);
    if (!raw) return;
    if (ufs_read_file(full_path, raw, (uint32_t)sz) <= 0) {
        free(raw);
        return;
    }

    libimg_allocator_t alloc = { img_alloc_cb, img_free_cb };
    libimg_image_t* decoded = g_img->decode_auto(raw, (uint32_t)sz, &alloc);
    free(raw);
    if (!decoded || !decoded->pixels || decoded->width == 0U || decoded->height == 0U) {
        if (decoded && g_img->free_image) g_img->free_image(decoded, &alloc);
        return;
    }

    for (uint32_t dy = 0U; dy < target_h; dy++) {
        uint32_t sy = (dy * decoded->height) / target_h;
        for (uint32_t dx = 0U; dx < target_w; dx++) {
            uint32_t sx = (dx * decoded->width) / target_w;
            out_sprite->pixels[dy * target_w + dx] = decoded->pixels[sy * decoded->width + sx];
        }
    }
    out_sprite->w      = target_w;
    out_sprite->h      = target_h;
    out_sprite->loaded = true;

    if (g_img->free_image) g_img->free_image(decoded, &alloc);
}

static void vev_draw_toolbar_icons(void) {
    uint32_t ox = 0U, oy = 0U;
    host_get_win_origin(&ox, &oy);
    uint32_t iy = oy + TOOLBAR_Y + ((TOOLBAR_BTN_H - ICON_DRAW_SIZE) / 2U);

    if (g_ico_back.loaded) {
        draw_rgba_rect(ox + btn_back_x + 9U, iy, g_ico_back.w, g_ico_back.h, g_ico_back.w, g_ico_back.pixels);
    }
    if (g_ico_forward.loaded) {
        draw_rgba_rect(ox + btn_forward_x + 9U, iy, g_ico_forward.w, g_ico_forward.h, g_ico_forward.w, g_ico_forward.pixels);
    }
    if (g_ico_home.loaded) {
        draw_rgba_rect(ox + btn_home_x + 9U, iy, g_ico_home.w, g_ico_home.h, g_ico_home.w, g_ico_home.pixels);
    }
}

static void vev_update_hover_cursor(void) {
    if (!boot_api_bridge) return;
    int32_t mx = boot_api_bridge->io.mouse_x;
    int32_t my = boot_api_bridge->io.mouse_y;

    uint32_t ox = 0U, oy = 0U;
    host_get_win_origin(&ox, &oy);
    int32_t lx = mx - (int32_t)ox;
    int32_t ly = my - (int32_t)oy;

    uint32_t desired = (uint32_t)CURSOR_NORMAL;
    if (g_engine && g_engine->hit_test_link && g_engine->hit_test_link(mx, my) >= 0) {
        desired = (uint32_t)CURSOR_HAND;
    } else if (lx >= (int32_t)UI_MARGIN_X && lx <= (int32_t)(UI_MARGIN_X + addr_bar_w) &&
               ly >= (int32_t)ADDR_BAR_Y && ly <= (int32_t)(ADDR_BAR_Y + ADDR_BAR_H)) {
        desired = (uint32_t)CURSOR_TEXT;
    }

    if (desired != g_active_cursor_mode) {
        g_active_cursor_mode = desired;
        if (desired == (uint32_t)CURSOR_HAND && g_cur_hand.loaded) {
            widget_user_set_custom_cursor(g_cur_hand.w, g_cur_hand.h, g_cur_hand.pixels);
        } else if (desired == (uint32_t)CURSOR_TEXT && g_cur_text.loaded) {
            widget_user_set_custom_cursor(g_cur_text.w, g_cur_text.h, g_cur_text.pixels);
        } else if (desired == (uint32_t)CURSOR_NORMAL && g_cur_normal.loaded) {
            widget_user_set_custom_cursor(g_cur_normal.w, g_cur_normal.h, g_cur_normal.pixels);
        } else {
            widget_user_set_cursor(desired);
        }
    }
}

static uint32_t vev_calc_wrap_cols(void) {
    uint32_t cw = (cur_win_w > (UI_MARGIN_X * 2U + 16U)) ? (cur_win_w - (UI_MARGIN_X * 2U + 16U)) : 256U;
    uint32_t cols = cw / 8U;
    return (cols >= 24U) ? cols : 24U;
}

static void vev_update_status(const char* msg) {
    vev_strcpy(last_status, msg, sizeof(last_status));
    if (lbl_status_id != 0U) {
        widget_user_set_text(lbl_status_id, last_status);
    }
}

static void vev_update_address_bar(void) {
    if (typing_url) {
        vev_strcpy(addr_display, "URL: ", sizeof(addr_display));
        uint32_t d = 5U, i = 0U;
        while (input_url[i] != '\0' && (d + 2U) < sizeof(addr_display)) addr_display[d++] = input_url[i++];
        addr_display[d++] = '_';
        addr_display[d]   = '\0';
    } else if (typing_link_num) {
        vev_strcpy(addr_display, "Lenke #: ", sizeof(addr_display));
        uint32_t d = 9U, i = 0U;
        while (input_url[i] != '\0' && (d + 2U) < sizeof(addr_display)) addr_display[d++] = input_url[i++];
        addr_display[d++] = '_';
        addr_display[d]   = '\0';
    } else {
        vev_strcpy(addr_display, current_url, sizeof(addr_display));
    }
    if (btn_addr_id != 0U) {
        widget_user_set_text(btn_addr_id, addr_display);
    }
}

static void vev_render_viewport(void) {
    if (g_engine && g_engine->render) {
        g_engine->render(last_status, scroll_line, &total_lines, &visible_lines);
    } else {
        widget_textbox_clear();
        widget_textbox_print("FEIL: Kunne ikke laste /LibSys/VEV_ENG.ELF!\n");
    }
    io_refresh_screen();
    vev_draw_toolbar_icons();
}

static void vev_on_progress(uint32_t pct, const char* status_txt, const char* active_url) {
    if (prog_bar_id != 0U) widget_user_set_progressbar(prog_bar_id, pct);
    if (status_txt) vev_update_status(status_txt);
    if (active_url && active_url[0] != '\0') {
        vev_strcpy(current_url, active_url, sizeof(current_url));
        vev_update_address_bar();
    }
    io_refresh_screen();
    vev_draw_toolbar_icons();
}

static void vev_load_welcome_page(void) {
    static const char welcome_html[] =
        "<html><head><title>Vev Startside</title></head><body>"
        "<h1>Velkommen til Vev Nettleser</h1>"
        "<p>Modulaer nettlesermotor lastet dynamisk fra /LibSys/VEV_ENG.ELF</p>"
        "<hr>"
        "<h2>Motorstatus</h2>"
        "<p id='js_status'>Venter pa JavaScript-motor...</p>"
        "<p id='js_math'></p>"
        "<hr>"
        "<h2>Hurtiglenker (HTTP &amp; HTTPS)</h2>"
        "<li><a href='http://example.com'>Example.com (HTTP)</a></li>"
        "<li><a href='https://example.com'>Example.com (HTTPS / TLS 1.2)</a></li>"
        "<script>"
        "var navn = 'VEV_JS.ELF';"
        "var a = 6; var b = 7; var svar = a * b;"
        "document.getElementById('js_status').innerHTML = 'JavaScript-motor (' + navn + ') er AKTIV og kjorbar!';"
        "document.getElementById('js_math').innerHTML = 'Live JS-beregning: 6 * 7 = ' + svar;"
        "console.log('Vev JavaScript-motor startet uten feil.');"
        "</script>"
        "</body></html>";

    vev_strcpy(current_url, "vev://start", sizeof(current_url));
    typing_url      = false;
    typing_link_num = false;
    input_len       = 0U;
    input_url[0]    = '\0';
    scroll_line     = 0U;
    vev_update_address_bar();

    if (g_engine && g_engine->load_html_string) {
        g_engine->load_html_string(welcome_html, (uint32_t)(sizeof(welcome_html) - 1U), "vev://start", vev_calc_wrap_cols());
        vev_update_status(g_engine->has_js_engine && g_engine->has_js_engine()
                          ? "Klar (VEV_ENG + VEV_JS + TLS aktiv)"
                          : "Klar (VEV_ENG aktiv)");
    }
    if (prog_bar_id != 0U) widget_user_set_progressbar(prog_bar_id, 100U);
    vev_render_viewport();
}

static void vev_navigate(const char* url, bool push_history) {
    if (!url || url[0] == '\0') return;
    if (vev_streq(url, "vev://start")) {
        vev_load_welcome_page();
        return;
    }

    typing_url      = false;
    typing_link_num = false;
    scroll_line     = 0U;
    vev_strcpy(current_url, url, sizeof(current_url));
    vev_update_address_bar();

    if (push_history) {
        if (history_idx + 1 < history_count) history_count = history_idx + 1;
        if (history_count < MAX_HISTORY) {
            vev_strcpy(history_stack[history_count], url, MAX_LINK_URL);
            history_idx = history_count;
            history_count++;
        }
    }

    if (!g_engine || !g_engine->navigate) {
        vev_update_status("Vev-motor mangler.");
        vev_render_viewport();
        return;
    }

    char final_url[MAX_LINK_URL];
    char status_out[MAX_STATUS_LEN];
    final_url[0]  = '\0';
    status_out[0] = '\0';

    bool ok = g_engine->navigate(url,
                                 vev_calc_wrap_cols(),
                                 vev_on_progress,
                                 final_url,
                                 sizeof(final_url),
                                 status_out,
                                 sizeof(status_out));
    if (ok && final_url[0] != '\0') {
        vev_strcpy(current_url, final_url, sizeof(current_url));
        vev_update_address_bar();
    }
    if (status_out[0] != '\0') vev_update_status(status_out);
    if (prog_bar_id != 0U) widget_user_set_progressbar(prog_bar_id, ok ? 100U : 0U);
    io_update_input();
    while (io_has_new_key()) { (void)io_get_char(); }
    typing_url = false;
    typing_link_num = false;
    vev_update_address_bar();
    vev_render_viewport();
}

static void vev_apply_layout(uint32_t w, uint32_t h) {
    if (w < VEV_MIN_WIN_W) w = VEV_MIN_WIN_W;
    if (h < VEV_MIN_WIN_H) h = VEV_MIN_WIN_H;
    cur_win_w = w;
    cur_win_h = h;

    uint32_t x = UI_MARGIN_X;
    uint32_t icon_bw = g_ico_back.loaded ? 36U : 54U;
    btn_back_x = x;
    widget_user_set_bounds(btn_back_id,    x, TOOLBAR_Y, icon_bw, TOOLBAR_BTN_H); x += icon_bw + TOOLBAR_BTN_GAP;

    uint32_t fwd_bw = g_ico_forward.loaded ? 36U : 54U;
    btn_forward_x = x;
widget_user_set_bounds(btn_forward_id, x, TOOLBAR_Y, fwd_bw, TOOLBAR_BTN_H); x += fwd_bw + TOOLBAR_BTN_GAP;
uint32_t home_bw = g_ico_home.loaded ? 36U : 54U;
btn_home_x = x;
widget_user_set_bounds(btn_home_id,    x, TOOLBAR_Y, home_bw, TOOLBAR_BTN_H); x += home_bw + TOOLBAR_BTN_GAP;
widget_user_set_bounds(btn_reload_id,  x, TOOLBAR_Y, 50U, TOOLBAR_BTN_H); x += 50U + TOOLBAR_BTN_GAP;
widget_user_set_bounds(btn_up_id,      x, TOOLBAR_Y, 42U, TOOLBAR_BTN_H); x += 42U + TOOLBAR_BTN_GAP;
widget_user_set_bounds(btn_down_id,    x, TOOLBAR_Y, 42U, TOOLBAR_BTN_H); x += 42U + TOOLBAR_BTN_GAP;
uint32_t right_edge = w - UI_MARGIN_X;
if (right_edge > x + 40U) {
widget_user_set_bounds(prog_bar_id, x, TOOLBAR_Y + 4U, right_edge - x, TOOLBAR_BTN_H - 8U);
}
uint32_t go_w = 56U;
addr_bar_w = (w > (UI_MARGIN_X * 2U + go_w + 6U)) ? (w - (UI_MARGIN_X * 2U + go_w + 6U)) : 120U;
widget_user_set_bounds(btn_addr_id, UI_MARGIN_X, ADDR_BAR_Y, addr_bar_w, ADDR_BAR_H);
widget_user_set_bounds(btn_go_id,   UI_MARGIN_X + addr_bar_w + 6U, ADDR_BAR_Y, go_w, ADDR_BAR_H);
uint32_t status_y = h - STATUS_BAR_H - 4U;
uint32_t content_h = (status_y > CONTENT_Y + 8U) ? (status_y - CONTENT_Y - 4U) : 120U;
uint32_t content_w = w - (UI_MARGIN_X * 2U);
if (g_engine && g_engine->set_viewport) {
g_engine->set_viewport(UI_MARGIN_X, CONTENT_Y, content_w, content_h);
}
widget_user_set_bounds(lbl_status_id, UI_MARGIN_X, status_y, content_w, STATUS_BAR_H);
}

void main(void) {
    vev_load_config();
    window_user_create(VEV_WIN_X, VEV_WIN_Y, VEV_WIN_W, VEV_WIN_H, VEV_COLOR_BG, "Vev Nettleser");

    if (user_dl_open("/LibSys/LIBIMG.ELF", &g_img_storage) != NULL) {
        g_img = &g_img_storage;
    }
    vev_load_scaled_sprite(g_cfg.icon_dir,   g_cfg.icon_back,      ICON_DRAW_SIZE,  ICON_DRAW_SIZE,  &g_ico_back);
    vev_load_scaled_sprite(g_cfg.icon_dir,   g_cfg.icon_forward,   ICON_DRAW_SIZE,  ICON_DRAW_SIZE,  &g_ico_forward);
    vev_load_scaled_sprite(g_cfg.icon_dir,   g_cfg.icon_home,      ICON_DRAW_SIZE,  ICON_DRAW_SIZE,  &g_ico_home);
    vev_load_scaled_sprite(g_cfg.cursor_dir, g_cfg.cursor_default, CURSOR_MAX_SIZE, CURSOR_MAX_SIZE, &g_cur_normal);
    vev_load_scaled_sprite(g_cfg.cursor_dir, g_cfg.cursor_link,    CURSOR_MAX_SIZE, CURSOR_MAX_SIZE, &g_cur_hand);
    vev_load_scaled_sprite(g_cfg.cursor_dir, g_cfg.cursor_text,    CURSOR_MAX_SIZE, CURSOR_MAX_SIZE, &g_cur_text);

    btn_back_id    = widget_user_add_button(10U, 30U, 36U, 26U, VEV_COLOR_BTN_DEFAULT, g_ico_back.loaded ? "" : "Tilbake");
    btn_forward_id = widget_user_add_button(51U, 30U, 36U, 26U, VEV_COLOR_BTN_DEFAULT, g_ico_forward.loaded ? "" : "Frem");
    btn_home_id    = widget_user_add_button(92U, 30U, 36U, 26U, VEV_COLOR_BTN_DEFAULT, g_ico_home.loaded ? "" : "Hjem");
    btn_reload_id  = widget_user_add_button(133U, 30U, 50U, 26U, VEV_COLOR_BTN_DEFAULT, "Last");
    btn_up_id      = widget_user_add_button(188U, 30U, 42U, 26U, VEV_COLOR_BTN_SCROLL, "Opp");
    btn_down_id    = widget_user_add_button(235U, 30U, 42U, 26U, VEV_COLOR_BTN_SCROLL, "Ned");
    prog_bar_id    = widget_user_add_progressbar(282U, 34U, 428U, 18U, 0U, 100U, VEV_COLOR_PROGRESS);

    btn_addr_id    = widget_user_add_button(10U, 60U, 638U, 26U, VEV_COLOR_ADDR_BG, g_cfg.homepage);
    btn_go_id      = widget_user_add_button(654U, 60U, 56U, 26U, VEV_COLOR_BTN_GO, "Ga");
    lbl_status_id  = widget_user_add_label(10U, 434U, "Laster VEV_ENG.ELF...", 0x0090A4AEU);
    widget_user_add_textbox(UI_MARGIN_X, CONTENT_Y, VEV_WIN_W - (UI_MARGIN_X * 2U), 336U, "");

    vev_init_host_services();
    for (uint32_t attempt = 0U; attempt < 3U && !g_engine; attempt++) {
        g_engine = (vev_engine_api_t*)user_dl_open("/LibSys/VEV_ENG.ELF", &g_host_services);
        if (!g_engine) {
            for (volatile uint32_t d = 0U; d < 200000U; d++) {}
        }
    }

    vev_apply_layout(VEV_WIN_W, VEV_WIN_H);
    if (vev_streq(g_cfg.homepage, "vev://start")) {
        vev_load_welcome_page();
    } else {
        vev_navigate(g_cfg.homepage, true);
    }

    uint32_t prev_left = 0U;
    int32_t  prev_mx   = -9999;
    int32_t  prev_my   = -9999;

    while (1) {
        io_update_input();
        if (boot_api_bridge &&
            (boot_api_bridge->io.mouse_x != prev_mx || boot_api_bridge->io.mouse_y != prev_my)) {
            prev_mx = boot_api_bridge->io.mouse_x;
            prev_my = boot_api_bridge->io.mouse_y;
            vev_update_hover_cursor();
        }

        uint32_t nw = 0U, nh = 0U;
        widget_user_get_window_size(&nw, &nh);
        if (nw >= VEV_MIN_WIN_W && nh >= VEV_MIN_WIN_H && (nw != cur_win_w || nh != cur_win_h)) {
            vev_apply_layout(nw, nh);
            vev_render_viewport();
        }

        uint32_t clicked = widget_user_get_clicked_id();
        if (clicked != 0U) {
            uint32_t step = (visible_lines > 2U) ? (visible_lines / 2U) : 4U;
            if (clicked == btn_back_id) {
                if (history_idx > 0) {
                    history_idx--;
                    vev_navigate(history_stack[history_idx], false);
                }
            } else if (clicked == btn_forward_id) {
                if (history_idx + 1 < history_count) {
                    history_idx++;
                    vev_navigate(history_stack[history_idx], false);
                }
            } else if (clicked == btn_home_id) {
                vev_navigate(g_cfg.homepage, true);
            } else if (clicked == btn_reload_id) {
                vev_navigate(current_url, false);
            } else if (clicked == btn_up_id) {
                scroll_line = (scroll_line > step) ? (scroll_line - step) : 0U;
                vev_render_viewport();
            } else if (clicked == btn_down_id) {
                if (scroll_line + step < total_lines) scroll_line += step;
                vev_render_viewport();
            } else if (clicked == btn_addr_id) {
                typing_url = true;
                typing_link_num = false;
                input_url[0] = '\0';
                input_len = 0U;
                vev_update_address_bar();
                vev_draw_toolbar_icons();
                io_refresh_screen();
            } else if (clicked == btn_go_id) {
                if (typing_url && input_len > 0U) vev_navigate(input_url, true);
                else vev_navigate(current_url, false);
            }
        }

        if (boot_api_bridge && g_engine && g_engine->hit_test_link) {
            uint32_t cur_left = boot_api_bridge->io.left_pressed;
            bool is_toolbar_click = (clicked == btn_back_id || clicked == btn_forward_id ||
                                     clicked == btn_home_id || clicked == btn_reload_id ||
                                     clicked == btn_up_id   || clicked == btn_down_id ||
                                     clicked == btn_addr_id || clicked == btn_go_id);
            bool trigger_link_hit = (cur_left && !prev_left) || (clicked != 0U && !is_toolbar_click);
            if (trigger_link_hit) {
                int32_t hit = g_engine->hit_test_link(boot_api_bridge->io.mouse_x,
                                                      boot_api_bridge->io.mouse_y);
                if (hit >= 0) {
                    char target_url[MAX_LINK_URL];
                    if (g_engine->get_link((uint32_t)hit, target_url, sizeof(target_url), NULL, 0U)) {
                        vev_navigate(target_url, true);
                    }
                }
            }
            prev_left = cur_left;
        }

        if (io_has_new_key()) {
            char c = io_get_char();
            uint32_t step = (visible_lines > 2U) ? (visible_lines / 2U) : 4U;

            if (c == KEY_ESC) {
                typing_url = false;
                typing_link_num = false;
                vev_update_address_bar();
                vev_draw_toolbar_icons();
                io_refresh_screen();
            } else if (typing_link_num) {
                if (c == '\n' || c == '\r') {
                    uint32_t num = 0U;
                    for (uint32_t i = 0U; i < input_len; i++) {
                        if (input_url[i] >= '0' && input_url[i] <= '9') {
                            num = (num * 10U) + (uint32_t)(input_url[i] - '0');
                        }
                    }
                    typing_link_num = false;
                    vev_update_address_bar();
                    if (g_engine && num >= 1U && num <= g_engine->get_link_count()) {
                        char target_url[MAX_LINK_URL];
                        if (g_engine->get_link(num - 1U, target_url, sizeof(target_url), NULL, 0U)) {
                            vev_navigate(target_url, true);
                        }
                    }
                } else if (c == '\b' && input_len > 0U) {
                    input_url[--input_len] = '\0';
                    vev_update_address_bar();
                    vev_draw_toolbar_icons();
                    io_refresh_screen();
                } else if (c >= '0' && c <= '9' && input_len < 4U) {
                    input_url[input_len++] = c;
                    input_url[input_len] = '\0';
                    vev_update_address_bar();
                    vev_draw_toolbar_icons();
                    io_refresh_screen();
                }
            } else if (!typing_url && (c == 'g' || c == 'G')) {
                typing_link_num = true;
                input_url[0] = '\0';
                input_len = 0U;
                vev_update_address_bar();
                vev_draw_toolbar_icons();
                io_refresh_screen();
            } else if (!typing_url && (c == 'w' || c == 'W')) {
                scroll_line = (scroll_line > step) ? (scroll_line - step) : 0U;
                vev_render_viewport();
            } else if (!typing_url && (c == 's' || c == 'S' || c == ' ')) {
                if (scroll_line + step < total_lines) scroll_line += step;
                vev_render_viewport();
            } else if (!typing_url && c >= '1' && c <= '9') {
                uint32_t link_idx = (uint32_t)(c - '1');
                if (g_engine && link_idx < g_engine->get_link_count()) {
                    char target_url[MAX_LINK_URL];
                    if (g_engine->get_link(link_idx, target_url, sizeof(target_url), NULL, 0U)) {
                        vev_navigate(target_url, true);
                    }
                }
            } else if (c == '\n' || c == '\r') {
                if (typing_url && input_len > 0U) {
                    vev_navigate(input_url, true);
                } else {
                    typing_url = true;
                    input_url[0] = '\0';
                    input_len = 0U;
                    vev_update_address_bar();
                    vev_draw_toolbar_icons();
                    io_refresh_screen();
                }
            } else if (c == '\b') {
                if (typing_url && input_len > 0U) {
                    input_url[--input_len] = '\0';
                    vev_update_address_bar();
                    vev_draw_toolbar_icons();
                    io_refresh_screen();
                } else if (!typing_url && history_idx > 0) {
                    history_idx--;
                    vev_navigate(history_stack[history_idx], false);
                }
            } else if (vev_is_printable((unsigned char)c)) {
                if (!typing_url) {
                    typing_url = true;
                    input_url[0] = '\0';
                    input_len = 0U;
                }
                if ((input_len + 1U) < MAX_LINK_URL) {
                    input_url[input_len++] = c;
                    input_url[input_len] = '\0';
                    vev_update_address_bar();
                    vev_draw_toolbar_icons();
                    io_refresh_screen();
                }
            }
        }
    }
}
