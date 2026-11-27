/* =======================================================================
 * FILE: Programs/vev/vev.c (DEL 1/6)
 * DESCRIPTION: Vev Nettleser - Modulær applikasjonskjerne (UI, historikk,
 *              bokmerker og hendelsesløkke).
 * ======================================================================= */

#include "libwidget.h"
#include "libgfx.h"
#include "user_fs.h"
#include "user_net.h"
#include "vev_net.h"
#include "vev_html.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void  window_user_create(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel);
extern void  io_refresh_screen(void);
extern void  io_update_input(void);
extern int   io_has_new_key(void);
extern char  io_get_char(void);
extern void* malloc(size_t bytes);
extern void  free(void* ptr);

enum {
    VEV_WIN_X             = 50U,
    VEV_WIN_Y             = 30U,
    VEV_WIN_W             = 720U,
    VEV_WIN_H             = 460U,
    VEV_MIN_WIN_W         = 460U,
    VEV_MIN_WIN_H         = 280U,

    UI_MARGIN_X           = 10U,
    UI_BOTTOM_PAD         = 10U,
    TOOLBAR_Y             = 30U,
    TOOLBAR_BTN_H         = 26U,
    TOOLBAR_BTN_GAP       = 5U,
    ADDR_BAR_Y            = 60U,
    ADDR_BAR_H            = 26U,
    CONTENT_Y             = 92U,

    MAX_HISTORY           = 24,
    MAX_BOOKMARKS         = 10U,
    MAX_LINK_URL          = VEV_NET_MAX_URL_LEN,
    MAX_BOOKMARK_LABEL    = 64U,
    MAX_STATUS_LEN        = 96U,
    LOCAL_FILE_MAX_BYTES  = 16384U,
    KEY_ESC               = 27
};

#define VEV_COLOR_BG            0x00181C24U
#define VEV_COLOR_BTN_DEFAULT   0x002E3440U
#define VEV_COLOR_BTN_SCROLL    0x0037474FU
#define VEV_COLOR_ADDR_BG       0x00232936U
#define VEV_COLOR_BTN_GO        0x001565C0U
#define VEV_COLOR_PROGRESS      0x002196F3U

typedef struct {
    char label[MAX_BOOKMARK_LABEL];
    char url[MAX_LINK_URL];
} vev_bookmark_t;

static vev_bookmark_t g_bookmarks[MAX_BOOKMARKS];
static uint32_t       g_bookmark_count = 0U;
static char           g_homepage[MAX_LINK_URL];

static uint32_t btn_back_id     = 0U;
static uint32_t btn_forward_id  = 0U;
static uint32_t btn_home_id     = 0U;
static uint32_t btn_reload_id   = 0U;
static uint32_t btn_up_id       = 0U;
static uint32_t btn_down_id     = 0U;
static uint32_t prog_bar_id     = 0U;
static uint32_t btn_addr_id     = 0U;
static uint32_t btn_go_id       = 0U;

static uint32_t cur_win_w       = VEV_WIN_W;
static uint32_t cur_win_h       = VEV_WIN_H;

static char     current_url[MAX_LINK_URL];
static char     last_status[MAX_STATUS_LEN];
static char     addr_display[MAX_LINK_URL + 32U];
static char     input_url[MAX_LINK_URL];
static uint32_t input_len       = 0U;
static bool     typing_url      = false;
static bool     typing_link_num = false;

static char     history_stack[MAX_HISTORY][MAX_LINK_URL];
static int      history_idx     = -1;
static int      history_max     = -1;

static uint32_t scroll_line     = 0U;
static uint32_t total_lines     = 1U;
/* =======================================================================
 * FILE: Programs/vev/vev.c (DEL 2/6)
 * DESCRIPTION: Strenghjelpere, adressefelt-oppdatering og innlasting av
 *              /Config/VEV.CFG.
 * ======================================================================= */

static void b_strcpy(char* dst, const char* src, uint32_t max_len) {
    if (!dst || !src || max_len == 0U) return;
    uint32_t i = 0U;
    while (src[i] != '\0' && (i + 1U) < max_len) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static bool b_streq(const char* a, const char* b) {
    if (!a || !b) return false;
    uint32_t i = 0U;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return false;
        i++;
    }
    return a[i] == b[i];
}

static bool b_starts_with_ci(const char* str, const char* prefix) {
    if (!str || !prefix) return false;
    for (uint32_t i = 0U; prefix[i] != '\0'; i++) {
        char a = str[i];
        char b = prefix[i];
        if (a == '\0') return false;
        if (a >= 'a' && a <= 'z') a = (char)(a - 'a' + 'A');
        if (b >= 'a' && b <= 'z') b = (char)(b - 'a' + 'A');
        if (a != b) return false;
    }
    return true;
}

static inline bool b_is_printable_ascii(unsigned char ch) {
    return (ch >= 32U && ch <= 126U);
}

static void b_int_to_str(int val, char* buf) {
    if (!buf) return;
    if (val == 0) {
        buf[0] = '0';
        buf[1] = '\0';
        return;
    }
    char tmp[16];
    uint32_t idx = 0U;
    if (val < 0) {
        *buf++ = '-';
        val = -val;
    }
    while (val > 0 && idx < (sizeof(tmp) - 1U)) {
        tmp[idx++] = (char)('0' + (val % 10));
        val /= 10;
    }
    uint32_t out = 0U;
    while (idx > 0U) buf[out++] = tmp[--idx];
    buf[out] = '\0';
}

static void vev_render_viewport(void);

static void vev_update_address_bar(void) {
    uint32_t pos = 0U;
    const uint32_t safe_limit = (uint32_t)sizeof(addr_display) - 2U;
    const char* prefix = typing_url ? "URL: " : (typing_link_num ? "Lenke #: " : "");

    for (uint32_t i = 0U; prefix[i] != '\0' && pos < safe_limit; i++) {
        addr_display[pos++] = prefix[i];
    }

    const char* src = (typing_url || typing_link_num) ? input_url : current_url;
    for (uint32_t i = 0U; src[i] != '\0' && pos < safe_limit; i++) {
        addr_display[pos++] = src[i];
    }

    if (typing_url || typing_link_num) {
        addr_display[pos++] = '_';
    }
    addr_display[pos] = '\0';

    if (btn_addr_id != 0U) {
        widget_user_set_text(btn_addr_id, addr_display);
    }
    io_refresh_screen();
}

static void vev_load_config(void) {
    const size_t cfg_cap = 4096U;
    g_bookmark_count = 0U;
    b_strcpy(g_homepage, "about:home", sizeof(g_homepage));

    uint8_t* raw = (uint8_t*)malloc(cfg_cap);
    if (!raw) return;

    int32_t n = ufs_read_file("/Config/VEV.CFG", raw, (uint32_t)(cfg_cap - 1U));
    if (n > 0) {
        raw[n] = '\0';
        uint32_t pos = 0U;
        char line[MAX_LINK_URL + MAX_BOOKMARK_LABEL];

        while (pos < (uint32_t)n && raw[pos] != '\0') {
            uint32_t out = 0U;
            while (pos < (uint32_t)n && raw[pos] != '\0') {
                char c = (char)raw[pos++];
                if (c == '\n') break;
                if (c == '\r') continue;
                if ((out + 1U) < sizeof(line)) line[out++] = c;
            }
            line[out] = '\0';
            if (line[0] == '\0' || line[0] == '#' || line[0] == '[') continue;

            int eq = -1;
            for (int i = 0; line[i] != '\0'; i++) {
                if (line[i] == '=') { eq = i; break; }
            }
            if (eq <= 0) continue;

            if (b_starts_with_ci(line, "homepage=")) {
                b_strcpy(g_homepage, &line[eq + 1], sizeof(g_homepage));
            } else if (b_starts_with_ci(line, "bookmark") && g_bookmark_count < MAX_BOOKMARKS) {
                const char* val = &line[eq + 1];
                int pipe = -1;
                for (int i = 0; val[i] != '\0'; i++) {
                    if (val[i] == '|') { pipe = i; break; }
                }
                if (pipe > 0) {
                    uint32_t max_lbl = MAX_BOOKMARK_LABEL - 1U;
                    uint32_t llen = ((uint32_t)pipe < max_lbl) ? (uint32_t)pipe : max_lbl;
                    for (uint32_t i = 0U; i < llen; i++) {
                        g_bookmarks[g_bookmark_count].label[i] = val[i];
                    }
                    g_bookmarks[g_bookmark_count].label[llen] = '\0';
                    b_strcpy(g_bookmarks[g_bookmark_count].url, &val[pipe + 1], MAX_LINK_URL);
                    g_bookmark_count++;
                }
            }
        }
    }
    free(raw);
}

/* =======================================================================
 * FILE: Programs/vev/vev.c (DEL 3/6)
 * DESCRIPTION: Dynamisk tekst-viewport og responsiv vinduslayout.
 * ======================================================================= */

static uint32_t vev_calc_wrap_cols(void) {
    uint32_t content_w = (cur_win_w > 28U) ? (cur_win_w - 28U) : 400U;
    uint32_t cols = content_w / 8U;
    return (cols >= 32U) ? cols : 32U;
}

static uint32_t vev_calc_visible_lines(void) {
    uint32_t content_h = (cur_win_h > (CONTENT_Y + UI_BOTTOM_PAD + 40U))
    ? (cur_win_h - CONTENT_Y - UI_BOTTOM_PAD - 40U)
    : 120U;
    uint32_t lines = content_h / 16U;
    return (lines >= 6U) ? lines : 6U;
}

static uint32_t vev_count_doc_lines(void) {
    const char* doc_buf = vev_html_get_doc_buffer();
    uint32_t    doc_len = vev_html_get_doc_length();
    if (!doc_buf || doc_len == 0U) return 1U;

    uint32_t lines = 1U;
    for (uint32_t i = 0U; i < doc_len; i++) {
        if (doc_buf[i] == '\n') lines++;
    }
    return lines;
}

static void vev_render_viewport(void) {
    total_lines = vev_count_doc_lines();
    uint32_t vis_lines = vev_calc_visible_lines();
    if (scroll_line >= total_lines) {
        scroll_line = (total_lines > 0U) ? (total_lines - 1U) : 0U;
    }

    widget_textbox_clear();

    widget_textbox_print("[");
    widget_textbox_print(last_status);
    widget_textbox_print("] ");

    char l1[16], l2[16];
    uint32_t end_l = scroll_line + vis_lines;
    if (end_l > total_lines) end_l = total_lines;
    b_int_to_str((int)(scroll_line + 1U), l1);
    b_int_to_str((int)end_l, l2);

    const char* title = vev_html_get_title();
    widget_textbox_print("TITTEL  : ");
    if (title && *title != '\0') {
        widget_textbox_print(title);
    } else {
        widget_textbox_print("(Ingen tittel)");
    }
    widget_textbox_print("  |  Linje ");
    widget_textbox_print(l1);
    widget_textbox_print("-");
    widget_textbox_print(l2);
    widget_textbox_print(" av ");
    b_int_to_str((int)total_lines, l1);
    widget_textbox_print(l1);
    widget_textbox_print("\n======================================================================\n");

    char*    doc_buf = vev_html_get_doc_buffer();
    uint32_t doc_len = vev_html_get_doc_length();
    if (!doc_buf || doc_len == 0U) {
        io_refresh_screen();
        return;
    }

    uint32_t cur_l = 0U;
    uint32_t start_pos = 0U;
    while (start_pos < doc_len && cur_l < scroll_line) {
        if (doc_buf[start_pos] == '\n') cur_l++;
        start_pos++;
    }

    uint32_t shown_l = 0U;
    uint32_t end_pos = start_pos;
    while (end_pos < doc_len && shown_l < vis_lines) {
        if (doc_buf[end_pos] == '\n') shown_l++;
        end_pos++;
    }

    char saved = doc_buf[end_pos];
    doc_buf[end_pos] = '\0';
    widget_textbox_print(&doc_buf[start_pos]);
    doc_buf[end_pos] = saved;
    io_refresh_screen();
}

static void vev_apply_layout(uint32_t win_w, uint32_t win_h) {
    if (win_w < VEV_MIN_WIN_W) win_w = VEV_MIN_WIN_W;
    if (win_h < VEV_MIN_WIN_H) win_h = VEV_MIN_WIN_H;
    cur_win_w = win_w;
    cur_win_h = win_h;

    uint32_t btn_count = 6U;
    uint32_t avail_w   = win_w - (UI_MARGIN_X * 2U);
    uint32_t pb_w      = (avail_w * 20U) / 100U;
    if (pb_w < 70U) pb_w = 70U;
    uint32_t btns_w    = avail_w - pb_w - TOOLBAR_BTN_GAP;
    uint32_t bw        = (btns_w - ((btn_count - 1U) * TOOLBAR_BTN_GAP)) / btn_count;

    uint32_t cx = UI_MARGIN_X;
    widget_user_set_bounds(btn_back_id,    cx, TOOLBAR_Y, bw, TOOLBAR_BTN_H); cx += bw + TOOLBAR_BTN_GAP;
    widget_user_set_bounds(btn_forward_id, cx, TOOLBAR_Y, bw, TOOLBAR_BTN_H); cx += bw + TOOLBAR_BTN_GAP;
    widget_user_set_bounds(btn_home_id,    cx, TOOLBAR_Y, bw, TOOLBAR_BTN_H); cx += bw + TOOLBAR_BTN_GAP;
    widget_user_set_bounds(btn_reload_id,  cx, TOOLBAR_Y, bw, TOOLBAR_BTN_H); cx += bw + TOOLBAR_BTN_GAP;
    widget_user_set_bounds(btn_up_id,      cx, TOOLBAR_Y, bw, TOOLBAR_BTN_H); cx += bw + TOOLBAR_BTN_GAP;
    widget_user_set_bounds(btn_down_id,    cx, TOOLBAR_Y, bw, TOOLBAR_BTN_H); cx += bw + TOOLBAR_BTN_GAP;
    if (prog_bar_id != 0U) {
        widget_user_set_bounds(prog_bar_id, cx, TOOLBAR_Y + 3U, win_w - cx - UI_MARGIN_X, 20U);
    }

    uint32_t go_w   = 49U;
    uint32_t addr_w = (avail_w > (go_w + TOOLBAR_BTN_GAP)) ? (avail_w - go_w - TOOLBAR_BTN_GAP) : 260U;
    widget_user_set_bounds(btn_addr_id, UI_MARGIN_X, ADDR_BAR_Y, addr_w, ADDR_BAR_H);
    widget_user_set_bounds(btn_go_id,   UI_MARGIN_X + addr_w + TOOLBAR_BTN_GAP, ADDR_BAR_Y, go_w, ADDR_BAR_H);
    widget_user_set_bounds(0U, UI_MARGIN_X, CONTENT_Y, avail_w, win_h - CONTENT_Y - UI_BOTTOM_PAD);
}
/* =======================================================================
 * FILE: Programs/vev/vev.c (DEL 4/6)
 * DESCRIPTION: Navigasjon og koordinering mellom vev_net og vev_html.
 * ======================================================================= */

static void vev_on_net_progress(uint32_t percent, const char* status_text, const char* active_url) {
    widget_user_set_progressbar(prog_bar_id, percent);
    if (status_text) {
        b_strcpy(last_status, status_text, sizeof(last_status));
    }
    if (active_url) {
        b_strcpy(current_url, active_url, MAX_LINK_URL);
        vev_update_address_bar();
    }
    vev_render_viewport();
}

static void vev_navigate(const char* url, bool push_history) {
    static const char SCHEME_ABOUT[] = "about:home";
    static const char SCHEME_FILE[]  = "file://";
    static const char HTTP_PREFIX[]  = "HTTP ";

    if (!url || *url == '\0') return;
    while (*url == ' ') url++;
    if (*url == '\0') return;

    typing_url      = false;
    typing_link_num = false;
    scroll_line     = 0U;

    b_strcpy(current_url, url, MAX_LINK_URL);
    b_strcpy(input_url, url, MAX_LINK_URL);
    input_len = 0U;
    while (input_url[input_len] != '\0') input_len++;

    if (push_history) {
        if (history_idx < 0 || !b_streq(history_stack[history_idx], current_url)) {
            if (history_idx + 1 < MAX_HISTORY) {
                history_idx++;
                history_max = history_idx;
                b_strcpy(history_stack[history_idx], current_url, MAX_LINK_URL);
            }
        }
    }

    uint32_t wrap_cols = vev_calc_wrap_cols();

    if (b_starts_with_ci(url, SCHEME_ABOUT)) {
        widget_user_set_progressbar(prog_bar_id, 100U);
        b_strcpy(last_status, "Startside", sizeof(last_status));
        vev_update_address_bar();

        vev_html_reset();
        const size_t home_buf_cap = 4096U;
        const size_t safe_margin  = 256U;
        char* home_buf = (char*)malloc(home_buf_cap);
        if (home_buf) {
            uint32_t hp = 0U;
            const char* hdr = "<html><head><title>Vev Nettleser</title></head><body>"
            "<h1>Vev Nettleser v2.2 (Modulær)</h1>"
            "<p>Klikk paa adressefeltet oeverst eller skriv direkte paa tastaturet "
            "og trykk ENTER / klikk Gaa, eller velg et bokmerke fra /Config/VEV.CFG:</p><ul>";
            for (uint32_t i = 0U; hdr[i] != '\0' && hp < (home_buf_cap - safe_margin); i++) {
                home_buf[hp++] = hdr[i];
            }

            for (uint32_t b = 0U; b < g_bookmark_count; b++) {
                const char* s1 = "<li><a href=\"";
                const char* s2 = "\">";
                const char* s3 = "</a></li>";
                for (uint32_t i = 0U; s1[i] && hp < (home_buf_cap - safe_margin); i++) home_buf[hp++] = s1[i];
                for (uint32_t i = 0U; g_bookmarks[b].url[i] && hp < (home_buf_cap - safe_margin); i++) home_buf[hp++] = g_bookmarks[b].url[i];
                for (uint32_t i = 0U; s2[i] && hp < (home_buf_cap - safe_margin); i++) home_buf[hp++] = s2[i];
                for (uint32_t i = 0U; g_bookmarks[b].label[i] && hp < (home_buf_cap - safe_margin); i++) home_buf[hp++] = g_bookmarks[b].label[i];
                for (uint32_t i = 0U; s3[i] && hp < (home_buf_cap - safe_margin); i++) home_buf[hp++] = s3[i];
            }

            const char* ftr = "</ul><hr><p>Tips: Bokmerkene kan endres i Kontrollpanelet under "
            "Nettleser (/Config/VEV.CFG).</p></body></html>";
            for (uint32_t i = 0U; ftr[i] != '\0' && (hp + 1U) < home_buf_cap; i++) {
                home_buf[hp++] = ftr[i];
            }
            home_buf[hp] = '\0';

            vev_html_parse(home_buf, hp, SCHEME_ABOUT, wrap_cols);
            free(home_buf);
        }
        vev_render_viewport();
        return;
    }

    if (b_starts_with_ci(url, SCHEME_FILE)) {
        widget_user_set_progressbar(prog_bar_id, 40U);
        b_strcpy(last_status, "Leser lokal fil...", sizeof(last_status));
        vev_update_address_bar();
        vev_render_viewport();

        const char* path = url + (sizeof(SCHEME_FILE) - 1U);
        uint8_t* buf = (uint8_t*)malloc(LOCAL_FILE_MAX_BYTES);
        if (!buf) return;

        int32_t n = ufs_read_file(path, buf, LOCAL_FILE_MAX_BYTES - 1U);
        widget_user_set_progressbar(prog_bar_id, 100U);

        if (n > 0) {
            buf[n] = '\0';
            b_strcpy(last_status, "OK (Lokal fil)", sizeof(last_status));
            vev_html_parse((const char*)buf, (uint32_t)n, url, wrap_cols);
        } else {
            b_strcpy(last_status, "Fil ikke funnet", sizeof(last_status));
            vev_html_reset();
            vev_html_append_text("Kunne ikke lese lokal fil: ");
            vev_html_append_text(path);
        }
        free(buf);
        vev_render_viewport();
        return;
    }

    /* Ekstern nettressurs: Delegerer hele HTTP/HTTPS- og redirect-kjeden til vev_net */
    vev_net_response_t net_res;
    if (!vev_net_fetch_url(url, vev_on_net_progress, &net_res)) {
        widget_user_set_progressbar(prog_bar_id, 0U);
        b_strcpy(last_status, net_res.diag_msg, sizeof(last_status));

        vev_html_reset();
        char err_buf[16];
        b_int_to_str((int)net_res.kernel_raw_code, err_buf);

        vev_html_append_text("Klarte ikke aa laste siden: ");
        vev_html_append_text((*net_res.final_url != '\0') ? net_res.final_url : url);
        vev_html_append_text("\nArsak: ");
        vev_html_append_text(net_res.diag_msg);
        vev_html_append_text("\nKjerne-returverdi: ");
        vev_html_append_text(err_buf);

        vev_net_free_response(&net_res);
        vev_render_viewport();
        return;
    }

    b_strcpy(current_url, net_res.final_url, MAX_LINK_URL);
    vev_update_address_bar();

    const size_t prefix_len = sizeof(HTTP_PREFIX) - 1U;
    b_strcpy(last_status, HTTP_PREFIX, sizeof(last_status));
    if (sizeof(last_status) > prefix_len) {
        b_int_to_str((int)net_res.http_status, last_status + prefix_len);
    }

    const char* body = (const char*)(net_res.raw_data + net_res.body_offset);
    uint32_t body_len = (net_res.raw_len > net_res.body_offset)
    ? (net_res.raw_len - net_res.body_offset)
    : 0U;
    vev_html_parse(body, body_len, net_res.final_url, wrap_cols);

    widget_user_set_progressbar(prog_bar_id, 100U);
    vev_net_free_response(&net_res);
    vev_render_viewport();
}
/* =======================================================================
 * FILE: Programs/vev/vev.c (DEL 5/6)
 * DESCRIPTION: Hovedprogram (main) - Opprettelse av vindu, widgets og
 *              knappehendelser.
 * ======================================================================= */

void main(void) {
    vev_load_config();
    window_user_create(VEV_WIN_X, VEV_WIN_Y, VEV_WIN_W, VEV_WIN_H, VEV_COLOR_BG, "Vev Nettleser");

    btn_back_id    = widget_user_add_button(10U,  TOOLBAR_Y, 64U, TOOLBAR_BTN_H, VEV_COLOR_BTN_DEFAULT, "Tilbake");
    btn_forward_id = widget_user_add_button(79U,  TOOLBAR_Y, 54U, TOOLBAR_BTN_H, VEV_COLOR_BTN_DEFAULT, "Frem");
    btn_home_id    = widget_user_add_button(138U, TOOLBAR_Y, 54U, TOOLBAR_BTN_H, VEV_COLOR_BTN_DEFAULT, "Hjem");
    btn_reload_id  = widget_user_add_button(197U, TOOLBAR_Y, 72U, TOOLBAR_BTN_H, VEV_COLOR_BTN_DEFAULT, "Oppdater");
    btn_up_id      = widget_user_add_button(274U, TOOLBAR_Y, 72U, TOOLBAR_BTN_H, VEV_COLOR_BTN_SCROLL,  "Rull Opp");
    btn_down_id    = widget_user_add_button(351U, TOOLBAR_Y, 76U, TOOLBAR_BTN_H, VEV_COLOR_BTN_SCROLL,  "Rull Ned");
    prog_bar_id    = widget_user_add_progressbar(432U, TOOLBAR_Y + 3U, 278U, 20U, 0, 100, VEV_COLOR_PROGRESS);

    btn_addr_id    = widget_user_add_button(10U,  ADDR_BAR_Y, 646U, ADDR_BAR_H, VEV_COLOR_ADDR_BG, "about:home");
    btn_go_id      = widget_user_add_button(661U, ADDR_BAR_Y, 49U,  ADDR_BAR_H, VEV_COLOR_BTN_GO,  "Gaa");

    widget_user_add_textbox(UI_MARGIN_X, CONTENT_Y, VEV_WIN_W - 20U, VEV_WIN_H - CONTENT_Y - 10U, "");

    vev_apply_layout(VEV_WIN_W, VEV_WIN_H);
    vev_navigate(g_homepage, true);

    while (1) {
        io_update_input();
        uint32_t win_w = 0U, win_h = 0U;
        widget_user_get_window_size(&win_w, &win_h);
        if (win_w > 0U && win_h > 0U && (win_w != cur_win_w || win_h != cur_win_h)) {
            vev_apply_layout(win_w, win_h);
            vev_render_viewport();
        }

        uint32_t ev_widget_id = 0U;
        uint32_t ev_type = widget_user_poll_event(&ev_widget_id);
        if (ev_type == WIDGET_EVENT_BUTTON_CLICK) {
            uint32_t step = vev_calc_visible_lines() / 2U;
            if (step == 0U) step = 4U;

            if (ev_widget_id == btn_back_id) {
                if (history_idx > 0) {
                    history_idx--;
                    vev_navigate(history_stack[history_idx], false);
                }
            } else if (ev_widget_id == btn_forward_id) {
                if (history_idx + 1 <= history_max) {
                    history_idx++;
                    vev_navigate(history_stack[history_idx], false);
                }
            } else if (ev_widget_id == btn_home_id) {
                vev_navigate(g_homepage, true);
            } else if (ev_widget_id == btn_reload_id) {
                vev_navigate(current_url, false);
            } else if (ev_widget_id == btn_up_id) {
                scroll_line = (scroll_line > step) ? (scroll_line - step) : 0U;
                vev_render_viewport();
            } else if (ev_widget_id == btn_down_id) {
                if (scroll_line + step < total_lines) scroll_line += step;
                vev_render_viewport();
            } else if (ev_widget_id == btn_addr_id) {
                typing_url = true;
                typing_link_num = false;
                b_strcpy(input_url, current_url, MAX_LINK_URL);
                input_len = 0U;
                while (input_url[input_len] != '\0') input_len++;
                vev_update_address_bar();
            } else if (ev_widget_id == btn_go_id) {
                if (typing_url && input_len > 0U) {
                    vev_navigate(input_url, true);
                } else {
                    vev_navigate(current_url, false);
                }
            }
        }
        /* =======================================================================
         * FILE: Programs/vev/vev.c (DEL 6/6)
         * DESCRIPTION: Tastaturhendelser og hurtigtaster for navigasjon og rulling.
         * ======================================================================= */

        if (io_has_new_key()) {
            char c = io_get_char();
            uint32_t step = vev_calc_visible_lines() / 2U;
            if (step == 0U) step = 4U;

            if (c == KEY_ESC) {
                typing_url = false;
                typing_link_num = false;
                vev_update_address_bar();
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
                    if (num >= 1U && num <= vev_html_get_link_count()) {
                        const vev_html_link_t* lnk = vev_html_get_link(num - 1U);
                        if (lnk) vev_navigate(lnk->url, true);
                    }
                } else if (c == '\b' && input_len > 0U) {
                    input_url[--input_len] = '\0';
                    vev_update_address_bar();
                } else if (c >= '0' && c <= '9' && input_len < 4U) {
                    input_url[input_len++] = c;
                    input_url[input_len] = '\0';
                    vev_update_address_bar();
                }
            } else if (!typing_url && (c == 'g' || c == 'G')) {
                typing_link_num = true;
                *input_url = '\0';
                input_len = 0U;
                vev_update_address_bar();
            } else if (!typing_url && (c == 'w' || c == 'W')) {
                scroll_line = (scroll_line > step) ? (scroll_line - step) : 0U;
                vev_render_viewport();
            } else if (!typing_url && (c == 's' || c == 'S' || c == ' ')) {
                if (scroll_line + step < total_lines) scroll_line += step;
                vev_render_viewport();
            } else if (!typing_url && c >= '1' && c <= '9') {
                uint32_t link_idx = (uint32_t)(c - '1');
                if (link_idx < vev_html_get_link_count()) {
                    const vev_html_link_t* lnk = vev_html_get_link(link_idx);
                    if (lnk) vev_navigate(lnk->url, true);
                }
            } else if (c == '\n' || c == '\r') {
                if (typing_url && input_len > 0U) {
                    vev_navigate(input_url, true);
                } else {
                    typing_url = true;
                    *input_url = '\0';
                    input_len = 0U;
                    vev_update_address_bar();
                }
            } else if (c == '\b') {
                if (typing_url && input_len > 0U) {
                    input_url[--input_len] = '\0';
                    vev_update_address_bar();
                } else if (!typing_url && history_idx > 0) {
                    history_idx--;
                    vev_navigate(history_stack[history_idx], false);
                }
            } else if (b_is_printable_ascii((unsigned char)c)) {
                if (!typing_url) {
                    typing_url = true;
                    *input_url = '\0';
                    input_len = 0U;
                }
                if ((input_len + 1U) < MAX_LINK_URL) {
                    input_url[input_len++] = c;
                    input_url[input_len] = '\0';
                    vev_update_address_bar();
                }
            }
        }
    }
}
