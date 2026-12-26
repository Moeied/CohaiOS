/* =======================================================================
• FILE: LibSys/vev/vev_render.c
• DESCRIPTION: Dynamisk 2D-layout- og tegnemotor (/LibSys/VEV_REND.ELF).
• ======================================================================= */
#include "vev_engine.h"
#include "vev_mem.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
static vev_host_services_t* g_host = NULL;
#define VEV_ESC_STYLE       '\x01'
#define VEV_STYLE_RESET     'R'
#define VEV_STYLE_LINK      'L'
#define VEV_STYLE_LINK_END  'l'
#define VEV_STYLE_HR        'H'
enum {
FONT_W       = 8U,
LINE_HEIGHT  = 16U,
PAD_X        = 8U,
PAD_Y        = 8U,
MAX_HITBOXES = 256U
};
typedef struct {
uint32_t x;
uint32_t y;
uint32_t w;
uint32_t h;
uint32_t link_index;
} vev_hitbox_t;
static uint32_t     g_vp_x = 10U, g_vp_y = 92U, g_vp_w = 700U, g_vp_h = 358U;
static vev_hitbox_t g_hitboxes[MAX_HITBOXES];
static uint32_t     g_hitbox_count = 0U;
static void rend_init(void) {
g_hitbox_count = 0U;
}
static void rend_set_viewport(uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
g_vp_x = x;
g_vp_y = y;
g_vp_w = (w >= 80U) ? w : 80U;
g_vp_h = (h >= 60U) ? h : 60U;
if (g_host && g_host->widget_set_bounds_fn) {
g_host->widget_set_bounds_fn(0U, g_vp_x, g_vp_y, g_vp_w, g_vp_h);
}
}
static void emit_style_tag(char code, uint8_t param) {
if (!g_host || !g_host->textbox_put_char_fn) return;
g_host->textbox_put_char_fn(VEV_ESC_STYLE);
g_host->textbox_put_char_fn(code);
if (code == VEV_STYLE_LINK) {
g_host->textbox_put_char_fn((char)param);
}
}
static void rend_draw(const char* title,
const char* status,
const char* doc_buf,
uint32_t doc_len,
uint32_t scroll_line,
uint32_t* out_total_lines,
uint32_t* out_visible_lines) {
(void)title;
(void)status;
g_hitbox_count = 0U;
if (!g_host || !g_host->textbox_clear_fn || !g_host->textbox_put_char_fn) return;
uint32_t max_cols = (g_vp_w > 16U) ? ((g_vp_w - 16U) / FONT_W) : 32U;
uint32_t max_rows = (g_vp_h > 16U) ? ((g_vp_h - 16U) / LINE_HEIGHT) : 6U;
if (max_cols == 0U) max_cols = 1U;
if (max_rows == 0U) max_rows = 1U;
uint32_t body_rows = (max_rows > 2U) ? (max_rows - 2U) : 1U;
if (out_visible_lines) *out_visible_lines = body_rows;
g_host->textbox_clear_fn();
emit_style_tag(VEV_STYLE_RESET, 0U);
if (!doc_buf || doc_len == 0U) {
if (out_total_lines) *out_total_lines = 1U;
if (g_host->refresh_screen_fn) g_host->refresh_screen_fn();
return;
}
uint32_t cur_line   = 0U;
uint32_t col        = 0U;
bool     in_link    = false;
uint32_t active_lnk = 0U;
uint32_t i = 0U;
while (i < doc_len && *(doc_buf + i) != '\0') {
char ch = *(doc_buf + i);
if (ch == VEV_ESC_STYLE && (i + 1U) < doc_len) {
char code = *(doc_buf + i + 1U);
i += 2U;
uint8_t param = 0U;
if (code == VEV_STYLE_LINK && i < doc_len) {
param = (uint8_t)(*(doc_buf + i));
i++;
active_lnk = (uint32_t)(param - 1U);
in_link = true;
} else if (code == VEV_STYLE_LINK_END || code == VEV_STYLE_RESET) {
in_link = false;
} else if (code == VEV_STYLE_HR) {
if (col > 0U) { cur_line++; col = 0U; }
if (cur_line >= scroll_line && (cur_line - scroll_line) < body_rows) {
emit_style_tag(VEV_STYLE_HR, 0U);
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
g_host->textbox_put_char_fn('\n');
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
g_host->textbox_put_char_fn(ch);
if (in_link) {
uint32_t vis_row = (cur_line - scroll_line);
uint32_t hx = g_vp_x + PAD_X + (col * FONT_W);
uint32_t hy = g_vp_y + PAD_Y + (vis_row * LINE_HEIGHT);
if (g_hitbox_count > 0U &&
(g_hitboxes + g_hitbox_count - 1U)->link_index == active_lnk &&
(g_hitboxes + g_hitbox_count - 1U)->y == hy) {
(g_hitboxes + g_hitbox_count - 1U)->w += FONT_W;
} else if (g_hitbox_count < MAX_HITBOXES) {
vev_hitbox_t* hb = g_hitboxes + g_hitbox_count;
hb->x          = hx;
hb->y          = hy;
hb->w          = FONT_W;
hb->h          = LINE_HEIGHT;
hb->link_index = active_lnk;
g_hitbox_count++;
}
}
}
col++;
i++;
}
if (out_total_lines) *out_total_lines = cur_line + 1U;
if (g_host->refresh_screen_fn) g_host->refresh_screen_fn();
}
static int32_t rend_hit_test(int32_t mouse_x, int32_t mouse_y) {
uint32_t ox = 0U, oy = 0U;
if (g_host && g_host->get_win_origin_fn) {
g_host->get_win_origin_fn(&ox, &oy);
}
int32_t lx = mouse_x - (int32_t)ox;
int32_t ly = mouse_y - (int32_t)oy;
if (lx < 0 || ly < 0) return -1;
uint32_t ux = (uint32_t)lx;
uint32_t uy = (uint32_t)ly;
for (uint32_t i = 0U; i < g_hitbox_count; i++) {
const vev_hitbox_t* hb = g_hitboxes + i;
if (ux >= hb->x && ux <= (hb->x + hb->w) &&
uy >= hb->y && uy <= (hb->y + hb->h)) {
return (int32_t)hb->link_index;
}
}
return -1;
}
static vev_render_api_t g_render_api;
void* vev_render_init(void* host_ctx) {
g_host = (vev_host_services_t*)host_ctx;
if (!g_host || g_host->abi_version != VEV_ENGINE_ABI_VERSION) return NULL;
g_render_api.abi_version = VEV_ENGINE_ABI_VERSION;
    g_render_api.init = rend_init;
    g_render_api.set_viewport = rend_set_viewport;
    g_render_api.draw = rend_draw;
    g_render_api.hit_test_link = rend_hit_test;
    return &g_render_api;
}
