/* =======================================================================
 * FILE: Programs/control/control.c
 * DESCRIPTION: Modulært, datadrevet Kontrollpanel for CohaiOS.
 * ======================================================================= */
#include "libwidget.h"
#include "libgfx.h"
#include "user_fs.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void  window_user_create(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel);
extern void  io_refresh_screen(void);
extern void  io_update_input(void);
extern int   io_has_new_key(void);
extern char  io_get_char(void);
extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

#define MAX_CATEGORIES   8U
#define MAX_SETTINGS     24U
#define MAX_STR_SHORT    48U
#define MAX_STR_LONG     128U
#define CFG_BUF_CAP      4096U

typedef struct {
    char     title[47 + 1];
    char     cfg_path[127 + 1];
    char     description[127 + 1];
    uint32_t btn_id;
} cp_category_t;

typedef struct {
    char key[47 + 1];
    char value[127 + 1];
    char section[47 + 1];
} cp_setting_t;

static cp_category_t g_cats[MAX_CATEGORIES];
static uint32_t      g_cat_count    = 0U;
static uint32_t      g_active_cat   = 0U;

static cp_setting_t  g_items[MAX_SETTINGS];
static uint32_t      g_item_count   = 0U;
static uint32_t      g_selected_idx = 0U;

static bool          g_edit_mode    = false;
static char          g_edit_buf[127 + 1];
static uint32_t      g_edit_len     = 0U;

static uint32_t      btn_prev_id    = 0U;
static uint32_t      btn_next_id    = 0U;
static uint32_t      btn_cycle_id   = 0U;
static uint32_t      btn_edit_id    = 0U;
static uint32_t      btn_save_id    = 0U;

static uint32_t      cur_win_w      = 660U;
static uint32_t      cur_win_h      = 420U;

static void str_copy(char* dst, const char* src, uint32_t max_len) {
    if (!dst || !src || max_len == 0U) return;
    uint32_t i = 0U;
    while (src[i] != '\0' && (i + 1U) < max_len) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static bool str_eq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (*a != *b) return false;
        a++; b++;
    }
    return (*a == '\0' && *b == '\0');
}

static void uint_to_str(uint32_t val, char* buf) {
    if (val == 0U) { buf[0 + 0] = '0'; buf[0 + 1] = '\0'; return; }
    char tmp[15 + 1];
    uint32_t idx = 0U;
    while (val > 0U && idx < 15U) {
        tmp[idx++] = (char)('0' + (val % 10U));
        val /= 10U;
    }
    uint32_t out = 0U;
    while (idx > 0U) buf[out++] = tmp[--idx];
    buf[out] = '\0';
}

static uint32_t read_line(const char* buf, uint32_t total, uint32_t pos, char* out_line, uint32_t max_len) {
    uint32_t out = 0U;
    while (pos < total && buf[pos] != '\0') {
        char c = buf[pos++];
        if (c == '\n') break;
        if (c == '\r') continue;
        if ((out + 1U) < max_len) out_line[out++] = c;
    }
    out_line[out] = '\0';
    return pos;
}

static void control_load_categories(void) {
    g_cat_count = 0U;
    uint8_t* raw = (uint8_t*)malloc(CFG_BUF_CAP);
    if (!raw) return;

    int32_t n = ufs_read_file("/Config/CONTROL.CFG", raw, CFG_BUF_CAP - 1U);
    if (n > 0) {
        raw[n] = '\0';
        uint32_t pos = 0U;
        char line[255 + 1];
        while (pos < (uint32_t)n && raw[pos] != '\0' && g_cat_count < MAX_CATEGORIES) {
            pos = read_line((const char*)raw, (uint32_t)n, pos, line, sizeof(line));
            if (line[0 + 0] == '\0' || line[0 + 0] == '#' || line[0 + 0] == '[') continue;

            int eq = -1;
            for (int i = 0; line[i] != '\0'; i++) {
                if (line[i] == '=') { eq = i; break; }
            }
            if (eq <= 0) continue;

            const char* val = &line[eq + 1];
            int p1 = -1, p2 = -1;
            for (int i = 0; val[i] != '\0'; i++) {
                if (val[i] == '|') {
                    if (p1 == -1) p1 = i;
                    else if (p2 == -1) p2 = i;
                    if (p2 != -1) break;
                }
            }
            if (p1 <= 0) continue;

            cp_category_t* cat = &g_cats[g_cat_count];
            uint32_t tlen = ((uint32_t)p1 < (MAX_STR_SHORT - 1U)) ? (uint32_t)p1 : (MAX_STR_SHORT - 1U);
            for (uint32_t i = 0U; i < tlen; i++) cat->title[i] = val[i];
            cat->title[tlen] = '\0';

            if (p2 > p1) {
                uint32_t plen = (uint32_t)(p2 - (p1 + 1));
                if (plen >= MAX_STR_LONG) plen = MAX_STR_LONG - 1U;
                for (uint32_t i = 0U; i < plen; i++) cat->cfg_path[i] = val[p1 + 1 + (int)i];
                cat->cfg_path[plen] = '\0';
                str_copy(cat->description, &val[p2 + 1], MAX_STR_LONG);
            } else {
                str_copy(cat->cfg_path, &val[p1 + 1], MAX_STR_LONG);
                cat->description[0 + 0] = '\0';
            }
            cat->btn_id = 0U;
            g_cat_count++;
        }
    }
    free(raw);
}

static void control_load_active_settings(void) {
    g_item_count   = 0U;
    g_selected_idx = 0U;
    g_edit_mode    = false;

    if (g_active_cat >= g_cat_count) return;

    uint8_t* raw = (uint8_t*)malloc(CFG_BUF_CAP);
    if (!raw) return;

    int32_t n = ufs_read_file(g_cats[g_active_cat].cfg_path, raw, CFG_BUF_CAP - 1U);
    if (n > 0) {
        raw[n] = '\0';
        uint32_t pos = 0U;
        char line[255 + 1];
        char cur_sec[47 + 1];
        cur_sec[0 + 0] = '\0';

        while (pos < (uint32_t)n && raw[pos] != '\0' && g_item_count < MAX_SETTINGS) {
            pos = read_line((const char*)raw, (uint32_t)n, pos, line, sizeof(line));
            if (line[0 + 0] == '\0' || line[0 + 0] == '#') continue;

            if (line[0 + 0] == '[') {
                str_copy(cur_sec, line, MAX_STR_SHORT);
                continue;
            }

            int eq = -1;
            for (int i = 0; line[i] != '\0'; i++) {
                if (line[i] == '=') { eq = i; break; }
            }
            if (eq <= 0) continue;

            char key_tmp[47 + 1];
            uint32_t klen = ((uint32_t)eq < (MAX_STR_SHORT - 1U)) ? (uint32_t)eq : (MAX_STR_SHORT - 1U);
            for (uint32_t i = 0U; i < klen; i++) key_tmp[i] = line[i];
            key_tmp[klen] = '\0';

            bool updated = false;
            if (str_eq(cur_sec, "[USER]")) {
                for (uint32_t j = 0U; j < g_item_count; j++) {
                    if (str_eq(g_items[j].key, key_tmp)) {
                        str_copy(g_items[j].value, &line[eq + 1], MAX_STR_LONG);
                        updated = true;
                        break;
                    }
                }
            }
            if (!updated) {
                str_copy(g_items[g_item_count].key, key_tmp, MAX_STR_SHORT);
                str_copy(g_items[g_item_count].value, &line[eq + 1], MAX_STR_LONG);
                str_copy(g_items[g_item_count].section, cur_sec, MAX_STR_SHORT);
                g_item_count++;
            }
        }
    }
    free(raw);
}

static void control_save_active_settings(void) {
    if (g_active_cat >= g_cat_count || g_item_count == 0U) return;

    char* out = (char*)malloc(CFG_BUF_CAP);
    if (!out) return;

    uint32_t pos = 0U;
    char last_sec[47 + 1];
    last_sec[0 + 0] = '\0';

    for (uint32_t i = 0U; i < g_item_count; i++) {
        if (g_items[i].section[0 + 0] != '\0' && !str_eq(last_sec, g_items[i].section)) {
            if (pos > 0U && (pos + 1U) < CFG_BUF_CAP) out[pos++] = '\n';
            for (uint32_t k = 0U; g_items[i].section[k] != '\0' && (pos + 2U) < CFG_BUF_CAP; k++) {
                out[pos++] = g_items[i].section[k];
            }
            if ((pos + 1U) < CFG_BUF_CAP) out[pos++] = '\n';
            str_copy(last_sec, g_items[i].section, MAX_STR_SHORT);
        }
        for (uint32_t k = 0U; g_items[i].key[k] != '\0' && (pos + 2U) < CFG_BUF_CAP; k++) {
            out[pos++] = g_items[i].key[k];
        }
        if ((pos + 1U) < CFG_BUF_CAP) out[pos++] = '=';
        for (uint32_t v = 0U; g_items[i].value[v] != '\0' && (pos + 2U) < CFG_BUF_CAP; v++) {
            out[pos++] = g_items[i].value[v];
        }
        if ((pos + 1U) < CFG_BUF_CAP) out[pos++] = '\n';
    }
    out[pos] = '\0';

    bool ok = ufs_write_file(g_cats[g_active_cat].cfg_path, (const uint8_t*)out, pos);
    free(out);

    if (ok) {
        widget_user_messagebox("Kontrollpanel", "Endringene er lagret til konfigurasjonsfilen!", 0U, 0U);
    } else {
        widget_user_messagebox("Kontrollpanel", "Kunne ikke lagre konfigurasjonsfilen.", 1U, 0U);
    }
}

static void control_cycle_selected_value(void) {
    if (g_selected_idx >= g_item_count) return;
    cp_setting_t* it = &g_items[g_selected_idx];

    if (str_eq(it->key, "position")) {
        if (str_eq(it->value, "bottom")) str_copy(it->value, "top", MAX_STR_LONG);
        else if (str_eq(it->value, "top")) str_copy(it->value, "left", MAX_STR_LONG);
        else if (str_eq(it->value, "left")) str_copy(it->value, "right", MAX_STR_LONG);
        else str_copy(it->value, "bottom", MAX_STR_LONG);
    } else if (str_eq(it->key, "panel_opacity") || str_eq(it->key, "menu_opacity")) {
        if (str_eq(it->value, "175")) str_copy(it->value, "215", MAX_STR_LONG);
        else if (str_eq(it->value, "215")) str_copy(it->value, "255", MAX_STR_LONG);
        else str_copy(it->value, "175", MAX_STR_LONG);
    } else if (str_eq(it->key, "dhcp") || str_eq(it->value, "true") || str_eq(it->value, "false")) {
        if (str_eq(it->value, "true")) str_copy(it->value, "false", MAX_STR_LONG);
        else str_copy(it->value, "true", MAX_STR_LONG);
    } else if (str_eq(it->key, "bgcolor")) {
        if (str_eq(it->value, "0x00212121")) str_copy(it->value, "0x001A237E", MAX_STR_LONG);
        else if (str_eq(it->value, "0x001A237E")) str_copy(it->value, "0x001B5E20", MAX_STR_LONG);
        else if (str_eq(it->value, "0x001B5E20")) str_copy(it->value, "0x003A6EA5", MAX_STR_LONG);
        else str_copy(it->value, "0x00212121", MAX_STR_LONG);
    } else {
        g_edit_mode = true;
        str_copy(g_edit_buf, it->value, MAX_STR_LONG);
        uint32_t l = 0U;
        while (g_edit_buf[l] != '\0') l++;
        g_edit_len = l;
    }
}

static void control_render_view(void) {
    widget_textbox_clear();
    if (g_cat_count == 0U) {
        widget_textbox_print("Ingen moduler funnet i /Config/CONTROL.CFG\n");
        io_refresh_screen();
        return;
    }

    cp_category_t* cat = &g_cats[g_active_cat];
    widget_textbox_print("KATEGORI: ");
    widget_textbox_print(cat->title);
    widget_textbox_print("  (");
    widget_textbox_print(cat->cfg_path);
    widget_textbox_print(")\n");
    if (cat->description[0 + 0] != '\0') {
        widget_textbox_print(cat->description);
        widget_textbox_print("\n");
    }
    widget_textbox_print("------------------------------------------------------------\n");

    for (uint32_t i = 0U; i < g_item_count; i++) {
        char num_buf[15 + 1];
        uint_to_str(i + 1U, num_buf);
        widget_textbox_print((i == g_selected_idx) ? " > [" : "   [");
        widget_textbox_print(num_buf);
        widget_textbox_print("] ");
        widget_textbox_print(g_items[i].key);
        widget_textbox_print(" = ");
        if (i == g_selected_idx && g_edit_mode) {
            widget_textbox_print(g_edit_buf);
            widget_textbox_print("_  [Skriv verdi + ENTER]");
        } else {
            widget_textbox_print(g_items[i].value);
        }
        widget_textbox_print("\n");
    }

    widget_textbox_print("------------------------------------------------------------\n");
    widget_textbox_print("Taster: [1-9] Velg linje | [SPACE] Bytt verdi | [E] Rediger | [S] Lagre\n");
    io_refresh_screen();
}

static void control_apply_layout(uint32_t win_w, uint32_t win_h) {
    if (win_w < 420U) win_w = 420U;
    if (win_h < 280U) win_h = 280U;
    cur_win_w = win_w;
    cur_win_h = win_h;

    uint32_t margin    = 10U;
    uint32_t top_y     = 30U;
    uint32_t sidebar_w = (win_w * 26U) / 100U;
    if (sidebar_w < 130U) sidebar_w = 130U;

    uint32_t btn_h     = 28U;
    uint32_t btn_gap   = 6U;
    for (uint32_t i = 0U; i < g_cat_count; i++) {
        if (g_cats[i].btn_id != 0U) {
            widget_user_set_bounds(g_cats[i].btn_id, margin, top_y + (i * (btn_h + btn_gap)), sidebar_w, btn_h);
        }
    }

    uint32_t content_x = margin + sidebar_w + margin;
    uint32_t content_w = (win_w > (content_x + margin)) ? (win_w - content_x - margin) : 200U;
    uint32_t toolbar_h = 28U;
    uint32_t box_y     = top_y + toolbar_h + 6U;
    uint32_t box_h     = (win_h > (box_y + margin)) ? (win_h - box_y - margin) : 160U;

    uint32_t act_count = 5U;
    uint32_t act_w     = (content_w - ((act_count - 1U) * 4U)) / act_count;
    widget_user_set_bounds(btn_prev_id,  content_x + (0U * (act_w + 4U)), top_y, act_w, toolbar_h);
    widget_user_set_bounds(btn_next_id,  content_x + (1U * (act_w + 4U)), top_y, act_w, toolbar_h);
    widget_user_set_bounds(btn_cycle_id, content_x + (2U * (act_w + 4U)), top_y, act_w, toolbar_h);
    widget_user_set_bounds(btn_edit_id,  content_x + (3U * (act_w + 4U)), top_y, act_w, toolbar_h);
    widget_user_set_bounds(btn_save_id,  content_x + (4U * (act_w + 4U)), top_y, act_w, toolbar_h);

    widget_user_set_bounds(0U, content_x, box_y, content_w, box_h);
    io_refresh_screen();
}

void main(void) {
    control_load_categories();

    window_user_create(90U, 50U, cur_win_w, cur_win_h, 0x00181C24U, "CohaiOS Kontrollpanel");

    for (uint32_t i = 0U; i < g_cat_count; i++) {
        g_cats[i].btn_id = widget_user_add_button(10U, 30U + (i * 34U), 150U, 28U, 0x00263238U, g_cats[i].title);
    }

    btn_prev_id  = widget_user_add_button(170U, 30U, 80U, 28U, 0x0037474FU, "Forrige");
    btn_next_id  = widget_user_add_button(254U, 30U, 80U, 28U, 0x0037474FU, "Neste");
    btn_cycle_id = widget_user_add_button(338U, 30U, 95U, 28U, 0x001565C0U, "Bytt verdi");
    btn_edit_id  = widget_user_add_button(437U, 30U, 85U, 28U, 0x0000838FU, "Rediger");
    btn_save_id  = widget_user_add_button(526U, 30U, 85U, 28U, 0x002E7D32U, "Lagre");

    widget_user_add_textbox(170U, 64U, 480U, 340U, "");

    control_load_active_settings();
    control_apply_layout(cur_win_w, cur_win_h);
    control_render_view();

    while (1) {
        io_update_input();

        uint32_t win_w = 0U, win_h = 0U;
        widget_user_get_window_size(&win_w, &win_h);
        if (win_w > 0U && win_h > 0U && (win_w != cur_win_w || win_h != cur_win_h)) {
            control_apply_layout(win_w, win_h);
            control_render_view();
        }

        uint32_t ev_id   = 0U;
        uint32_t ev_type = widget_user_poll_event(&ev_id);

        if (ev_type == WIDGET_EVENT_BUTTON_CLICK) {
            bool cat_hit = false;
            for (uint32_t i = 0U; i < g_cat_count; i++) {
if (ev_id == g_cats[i].btn_id) {
g_active_cat = i;
control_load_active_settings();
control_render_view();
cat_hit = true;
break;
}
}
if (!cat_hit) {
if (ev_id == btn_prev_id && g_item_count > 0U) {
g_edit_mode = false;
g_selected_idx = (g_selected_idx == 0U) ? (g_item_count - 1U) : (g_selected_idx - 1U);
control_render_view();
} else if (ev_id == btn_next_id && g_item_count > 0U) {
g_edit_mode = false;
g_selected_idx = (g_selected_idx + 1U) % g_item_count;
control_render_view();
} else if (ev_id == btn_cycle_id && g_item_count > 0U) {
control_cycle_selected_value();
control_render_view();
} else if (ev_id == btn_edit_id && g_item_count > 0U) {
g_edit_mode = !g_edit_mode;
if (g_edit_mode) {
str_copy(g_edit_buf, g_items[g_selected_idx].value, MAX_STR_LONG);
uint32_t l = 0U;
while (g_edit_buf[l] != '\0') l++;
g_edit_len = l;
}
control_render_view();
} else if (ev_id == btn_save_id) {
g_edit_mode = false;
control_save_active_settings();
control_render_view();
}
}
}
if (io_has_new_key()) {
char c = io_get_char();
if (g_edit_mode) {
if (c == '\n' || c == '\r') {
str_copy(g_items[g_selected_idx].value, g_edit_buf, MAX_STR_LONG);
g_edit_mode = false;
} else if (c == '\b') {
if (g_edit_len > 0U) {
g_edit_len--;
g_edit_buf[g_edit_len] = '\0';
}
} else if (c >= 32 && c <= 126 && (g_edit_len + 1U) < MAX_STR_LONG) {
g_edit_buf[g_edit_len++] = c;
g_edit_buf[g_edit_len] = '\0';
}
control_render_view();
} else {
if (c >= '1' && c <= '9') {
uint32_t idx = (uint32_t)(c - '1');
if (idx < g_item_count) {
g_selected_idx = idx;
control_render_view();
}
} else if (c == ' ') {
control_cycle_selected_value();
control_render_view();
} else if (c == 'e' || c == 'E') {
if (g_item_count > 0U) {
g_edit_mode = true;
str_copy(g_edit_buf, g_items[g_selected_idx].value, MAX_STR_LONG);
uint32_t l = 0U;
while (g_edit_buf[l] != '\0') l++;
g_edit_len = l;
control_render_view();
}
} else if (c == 's' || c == 'S') {
control_save_active_settings();
control_render_view();
}
}
}
}
}
