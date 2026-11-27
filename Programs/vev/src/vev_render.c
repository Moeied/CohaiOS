/* =======================================================================
 * FILE: Programs/vev/src/vev_render.c
 * DESCRIPTION: Kompositor-synkronisert renderer for Vev Nettleser.
 *              Mater farget/stilet dokument til vinduets tekstboks-widget
 *              og sporer eksakte muse-hitboxes for alle synlige lenker.
 * ======================================================================= */
#include "vev_render.h"
#include "libwidget.h"
#include "shared_api.h"
#include <stddef.h>

extern volatile shared_bridge_t *boot_api_bridge;
extern void io_refresh_screen(void);

enum {
    FONT_W       = 8U,
    LINE_HEIGHT  = 16U,
    PAD_X        = 8U,
    PAD_Y        = 8U,
    MAX_HITBOXES = 64U
};

typedef struct {
    uint32_t x;
    uint32_t y;
    uint32_t w;
    uint32_t h;
    uint32_t link_index;
} vev_link_hitbox_t;

static vev_viewport_t    g_vp = { 10U, 92U, 700U, 358U };
static vev_link_hitbox_t g_hitboxes[MAX_HITBOXES];
static uint32_t          g_hitbox_count = 0U;

void vev_render_init(void) {
    g_hitbox_count = 0U;
}

void vev_render_set_viewport(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    g_vp.x = x;
    g_vp.y = y;
    g_vp.w = (w >= 80U) ? w : 80U;
    g_vp.h = (h >= 60U) ? h : 60U;
    widget_user_set_bounds(0U, g_vp.x, g_vp.y, g_vp.w, g_vp.h);
}

static void emit_styled_char(char c) {
    widget_textbox_put_char(c);
}

static void emit_styled_str(const char* s) {
    if (!s) return;
    widget_textbox_print(s);
}

static void emit_style_tag(char code, uint8_t param) {
    widget_textbox_put_char(VEV_ESC_STYLE);
    widget_textbox_put_char(code);
    if (code == VEV_STYLE_LINK) {
        widget_textbox_put_char((char)param);
    }
}

void vev_render_draw(const char* title,
                     const char* status,
                     const char* doc_buf,
                     uint32_t doc_len,
                     uint32_t scroll_line,
                     uint32_t* out_total_lines,
                     uint32_t* out_visible_lines) {
    g_hitbox_count = 0U;

    uint32_t max_cols = (g_vp.w > 16U) ? ((g_vp.w - 16U) / FONT_W) : 32U;
    uint32_t max_rows = (g_vp.h > 16U) ? ((g_vp.h - 16U) / LINE_HEIGHT) : 6U;
    if (max_cols == 0U) max_cols = 1U;
    if (max_rows == 0U) max_rows = 1U;

    /* 2 linjer brukes til toppbanneret i tekstboksen */
    uint32_t body_rows = (max_rows > 2U) ? (max_rows - 2U) : 1U;
    if (out_visible_lines) *out_visible_lines = body_rows;

    widget_textbox_clear();
    emit_style_tag(VEV_STYLE_RESET, 0);

    (void)title;
    (void)status;
    if (!doc_buf || doc_len == 0U) {
        if (out_total_lines) *out_total_lines = 1U;
        io_refresh_screen();
        return;
    }

    uint32_t cur_line   = 0U;
    uint32_t col        = 0U;
    bool     in_link    = false;
    uint32_t active_lnk = 0U;

    uint32_t i = 0U;
    while (i < doc_len && doc_buf[i] != '\0') {
        char ch = doc_buf[i];

        if (ch == VEV_ESC_STYLE && (i + 1U) < doc_len) {
            char code = doc_buf[i + 1U];
            i += 2U;
            uint8_t param = 0U;
            if (code == VEV_STYLE_LINK && i < doc_len) {
                param = (uint8_t)doc_buf[i++];
                active_lnk = (uint32_t)(param - 1U);
                in_link = true;
            } else if (code == VEV_STYLE_LINK_END || code == VEV_STYLE_RESET) {
                in_link = false;
            } else if (code == VEV_STYLE_HR) {
                if (col > 0U) { cur_line++; col = 0U; }
                if (cur_line >= scroll_line && (cur_line - scroll_line) < body_rows) {
                    emit_style_tag(VEV_STYLE_HR, 0);
                }
                cur_line++;
                col = 0U;
                continue;
            }

            if (cur_line >= scroll_line && (cur_line - scroll_line) < body_rows) {
                emit_style_tag(code, param);
            }
            continue;
        }

        if (ch == '\n') {
            if (cur_line >= scroll_line && (cur_line - scroll_line) < body_rows) {
                emit_styled_char('\n');
            }
            cur_line++;
            col = 0U;
            i++;
            continue;
        }

        if (col >= max_cols) {
            cur_line++;
            col = 0U;
        }

        if (cur_line >= scroll_line && (cur_line - scroll_line) < body_rows) {
            emit_styled_char(ch);

            if (in_link) {
                uint32_t vis_row = (cur_line - scroll_line);
                uint32_t hx = g_vp.x + PAD_X + (col * FONT_W);
                uint32_t hy = g_vp.y + PAD_Y + (vis_row * LINE_HEIGHT);
                if (g_hitbox_count > 0U &&
                    g_hitboxes[g_hitbox_count - 1U].link_index == active_lnk &&
                    g_hitboxes[g_hitbox_count - 1U].y == hy) {
                    g_hitboxes[g_hitbox_count - 1U].w += FONT_W;
                } else if (g_hitbox_count < MAX_HITBOXES) {
                    g_hitboxes[g_hitbox_count].x          = hx;
                    g_hitboxes[g_hitbox_count].y          = hy;
                    g_hitboxes[g_hitbox_count].w          = FONT_W;
                    g_hitboxes[g_hitbox_count].h          = LINE_HEIGHT;
                    g_hitboxes[g_hitbox_count].link_index = active_lnk;
                    g_hitbox_count++;
                }
            }
        }

        col++;
        i++;
    }

    if (out_total_lines) {
        *out_total_lines = cur_line + 1U;
    }
    io_refresh_screen();
}

int32_t vev_render_hit_test_link(int32_t mouse_x, int32_t mouse_y) {
    uint32_t ox = boot_api_bridge ? boot_api_bridge->io.win_alloc_x : 0U;
    uint32_t oy = boot_api_bridge ? boot_api_bridge->io.win_alloc_y : 0U;
    int32_t lx = mouse_x - (int32_t)ox;
    int32_t ly = mouse_y - (int32_t)oy;
    if (lx < 0 || ly < 0) return -1;

    uint32_t ux = (uint32_t)lx;
    uint32_t uy = (uint32_t)ly;
    for (uint32_t i = 0U; i < g_hitbox_count; i++) {
        if (ux >= g_hitboxes[i].x && ux <= (g_hitboxes[i].x + g_hitboxes[i].w) &&
            uy >= g_hitboxes[i].y && uy <= (g_hitboxes[i].y + g_hitboxes[i].h)) {
            return (int32_t)g_hitboxes[i].link_index;
        }
    }
    return -1;
}
