// =======================================================================
// COHAI-OS WINDOW DESKTOP ENGINE - IMPLEMENTATION
// Fil: Graphics/window.c
// =======================================================================
#include "window.h"
#include "draw.h"
#include "display_manager.h"
#include "text.h"
#include "resource.h"

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

extern volatile bool window_manager_needs_update;

void default_window_mouse_down(Window* win, uint32_t mx, uint32_t my, uint32_t button);
void default_window_mouse_up(Window* win, uint32_t mx, uint32_t my, uint32_t button);

static bool win_tittel_er(const char* s1, const char* s2) {
    if (s1 == NULL || s2 == NULL) return false;
    while (*s1 && (*s1 == *s2)) { s1++; s2++; }
    return *s1 == *s2;
}

static uint32_t win_strlen(const char* s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

uint32_t window_get_client_top(const Window* win) {
    if (!win) return 0;
    uint32_t top = (win->tittel != NULL) ? 24U : 0U;
    if (win->menu_bar != NULL) top += win->menu_bar->height;
    if (win->tool_bar != NULL) top += win->tool_bar->height;
    return top;
}

uint32_t window_get_client_bottom(const Window* win) {
    if (!win) return 0;
    uint32_t bot = win->height;
    if (win->status_bar != NULL && bot > win->status_bar->height) {
        bot -= win->status_bar->height;
    }
    return bot;
}

Window* default_window_init(Window* win, uint32_t x_pos, uint32_t y_pos, uint32_t w, uint32_t h, uint32_t farge, const char* t) {
    if (win == NULL) return NULL;

    win->this = win;
    win->x = x_pos; win->y = y_pos; win->width = w; win->height = h;
    win->orig_x = x_pos; win->orig_y = y_pos; win->orig_width = w; win->orig_height = h;
    win->bakgrunns_farge = farge;
    win->titlebar_opacity = 215;
    win->bakgrunns_bilde = NULL;
    win->res = NULL;
    win->tittel = t;

    win->parent_window = NULL;
    win->children_head = NULL;

    win->menu_bar   = NULL;
    win->tool_bar   = NULL;
    win->status_bar = NULL;
    win->canvas_buf = NULL;
    win->canvas_x   = 0;
    win->canvas_y   = 0;
    win->canvas_w   = 0;
    win->canvas_h   = 0;
    win->owner_pid  = 0;
    win->on_bar_event = NULL;

    win->is_dragging = 0;
    win->drag_offset_x = 0;
    win->drag_offset_y = 0;
    win->is_minimized = 0;
    win->is_maximized = 0;

    win->init         = default_window_init;
    win->draw         = default_window_draw;
    win->destroy      = NULL;
    win->mouse_down   = default_window_mouse_down;
    win->mouse_up     = default_window_mouse_up;
    win->mouse_double = NULL;
    win->key_down     = NULL;
    win->key_up       = NULL;
    win->key_komb     = NULL;

    return win->this;
}

static void draw_window_menubar(Window* self) {
    WindowMenuBar* mb = self->menu_bar;
    if (!mb) return;

    uint32_t bar_y = self->y + ((self->tittel != NULL) ? 24U : 0U);
    draw_rect(self->x, bar_y, self->width, mb->height, mb->bg_color);
    draw_rect(self->x, bar_y + mb->height - 1U, self->width, 1U, 0x002C3748U);

    uint32_t cur_x = self->x + 6U;
    WindowMenu* m = mb->menus_head;
    while (m != NULL) {
        uint32_t tlen = win_strlen(m->title);
        uint32_t mw = tlen * 8U + 16U;
        m->x_offset = cur_x - self->x;
        m->width    = mw;

        if (mb->active_menu_id == m->id) {
            draw_rect(cur_x, bar_y + 1U, mw, mb->height - 2U, mb->active_bg);
        }
        if (m->title) {
            print_streng(cur_x + 8U, bar_y + 3U, m->title, mb->fg_color);
        }
        cur_x += mw + 2U;
        m = m->next;
    }
}

static void draw_window_menubar_dropdown(Window* self) {
    WindowMenuBar* mb = self->menu_bar;
    if (!mb || mb->active_menu_id == 0U) return;

    WindowMenu* active = mb->menus_head;
    while (active != NULL && active->id != mb->active_menu_id) {
        active = active->next;
    }
    if (!active || !active->items_head) return;

    uint32_t drop_x = self->x + active->x_offset;
    uint32_t drop_y = self->y + ((self->tittel != NULL) ? 24U : 0U) + mb->height;
    uint32_t item_h = 22U;
    uint32_t max_w  = 140U;

    WindowMenuItem* it = active->items_head;
    uint32_t count = 0;
    while (it != NULL) {
        uint32_t w = win_strlen(it->label) * 8U + 20U;
        if (w > max_w) max_w = w;
        count++;
        it = it->next;
    }

    uint32_t total_h = count * item_h + 4U;
    draw_rect(drop_x, drop_y, max_w, total_h, 0x001E2633U);
    draw_rect(drop_x, drop_y, max_w, 1U, 0x004A607AU);
    draw_rect(drop_x, drop_y + total_h - 1U, max_w, 1U, 0x004A607AU);
    draw_rect(drop_x, drop_y, 1U, total_h, 0x004A607AU);
    draw_rect(drop_x + max_w - 1U, drop_y, 1U, total_h, 0x004A607AU);

    uint32_t iy = drop_y + 2U;
    it = active->items_head;
    while (it != NULL) {
        if (it->label) {
            print_streng(drop_x + 10U, iy + 3U, it->label, mb->fg_color);
        }
        iy += item_h;
        it = it->next;
    }
}

static void draw_window_toolbar(Window* self) {
    WindowToolBar* tb = self->tool_bar;
    if (!tb) return;

    uint32_t bar_y = self->y + ((self->tittel != NULL) ? 24U : 0U);
    if (self->menu_bar != NULL) bar_y += self->menu_bar->height;

    draw_rect(self->x, bar_y, self->width, tb->height, tb->bg_color);
    draw_rect(self->x, bar_y + tb->height - 1U, self->width, 1U, 0x002C3748U);

    uint32_t cur_x = self->x + 6U;
    uint32_t btn_h = (tb->height > 6U) ? (tb->height - 6U) : tb->height;
    uint32_t btn_y = bar_y + 3U;

    WindowToolItem* it = tb->items_head;
    while (it != NULL) {
        uint32_t tlen = win_strlen(it->label);
        uint32_t bw = tlen * 8U + 16U;
        it->x_offset = cur_x - self->x;
        it->width    = bw;

        if (bw < 48U) bw = 48U;
        it->width = bw;
        draw_rect(cur_x, btn_y, bw, btn_h, it->bg_color);
        draw_rect_outline(cur_x, btn_y, bw, btn_h, 0x0064748BU);
        if (it->label && it->label[0] != 0) {
            print_streng(cur_x + 8U, btn_y + (btn_h - 8U) / 2U, it->label, it->fg_color);
        }
        cur_x += bw + 5U;
        it = it->next;
    }
}

static void draw_window_statusbar(Window* self) {
    WindowStatusBar* sb = self->status_bar;
    if (!sb || self->height <= sb->height) return;

    uint32_t bar_y = self->y + self->height - sb->height;
    draw_rect(self->x, bar_y, self->width, sb->height, sb->bg_color);
    draw_rect(self->x, bar_y, self->width, 1U, 0x00324258U);

    if (sb->left_text != NULL) {
        print_streng(self->x + 8U, bar_y + 3U, sb->left_text, sb->fg_color);
    }
    if (sb->right_text != NULL) {
        uint32_t rlen = win_strlen(sb->right_text);
        uint32_t rw = rlen * 8U + 12U;
        if (self->width > rw + 16U) {
            print_streng(self->x + self->width - rw, bar_y + 3U, sb->right_text, sb->fg_color);
        }
    }
}

void default_window_draw(Window* win) {
    if (win == NULL || win->this == NULL || win->is_minimized) return;

    Window* self = win->this;

    if (self->bakgrunns_farge != 0) {
        draw_rect(self->x, self->y, self->width, self->height, self->bakgrunns_farge);
    }

    if (self->bakgrunns_bilde != NULL) {
        extern void draw_image(int32_t x, int32_t y, const struct decoded_image_t* img);
        draw_image(self->x, self->y, self->bakgrunns_bilde);
    }

    if (self->tittel != NULL && (win_tittel_er(self->tittel, "Desktop") || win_tittel_er(self->tittel, "StatusPanel"))) {
        return;
    }

    if (self->tittel != NULL) {
        uint32_t tittel_hoyde = 24;
        uint32_t tb_color = (self->res && self->res->titlebar_color != 0)
            ? self->res->titlebar_color
            : 0x001565C0;
        uint8_t tb_alpha = (self->res && self->res->titlebar_opacity != 0U)
            ? self->res->titlebar_opacity
            : self->titlebar_opacity;
        draw_rect_alpha(self->x, self->y, self->width, tittel_hoyde, tb_color, tb_alpha);

        uint32_t tx = self->x + 8;
        if (self->res && self->res->icon != NULL) {
            resource_draw_icon_scaled(self->res->icon, self->x + 4, self->y + 4, 16, 16);
            tx = self->x + 24;
        }
        print_streng(tx, self->y + 4, self->tittel, 0x00FFFFFF);

        uint32_t knapp_y = self->y + 4;
        uint32_t start_x = self->x + self->width - 60;

        if (win_tittel_er(self->tittel, "Panel Innstillinger")) {
            draw_rect(start_x + 40, knapp_y, 16, 16, 0x00D32F2F);
        } else {
            draw_rect(start_x, knapp_y, 16, 16, 0x00FFD600);
            draw_rect(start_x + 20, knapp_y, 16, 16, 0x004CAF50);
            draw_rect(start_x + 40, knapp_y, 16, 16, 0x00D32F2F);
        }
    }

    draw_window_menubar(self);
    draw_window_toolbar(self);
    draw_window_statusbar(self);

    uint32_t client_top = window_get_client_top(self);
    uint32_t client_bot = window_get_client_bottom(self);

    ChildNode* current_child = self->children_head;
    while (current_child != NULL) {
        if (current_child->type == CHILD_TYPE_WIDGET && current_child->ptr != NULL) {
            Widget* w = (Widget*)current_child->ptr;

            if (w->type == WIDGET_TYPE_TEXTBOX && (w->id == 0xFFFF0001U || (w->x <= 8 && w->y <= client_top + 2U))) {
                w->x      = 4;
                w->y      = client_top + 2U;
                w->width  = (self->width > 8U) ? (self->width - 8U) : 0U;
                w->height = (client_bot > (w->y + 4U)) ? (client_bot - w->y - 4U) : 0U;
            }

            widget_draw(w, self->x, self->y);
        }
        else if (current_child->type == CHILD_TYPE_WINDOW && current_child->ptr != NULL) {
            Window* sub_win = (Window*)current_child->ptr;
            if (sub_win->draw != NULL) sub_win->draw(sub_win);
        }
        current_child = current_child->next;
    }

    if (self->canvas_buf != NULL && self->canvas_w > 0U && self->canvas_h > 0U) {
        uint32_t cx = self->x + self->canvas_x;
        uint32_t cy = self->y + self->canvas_y;
        uint32_t max_x = self->x + self->width;
        uint32_t max_y = self->y + client_bot;
        for (uint32_t row = 0U; row < self->canvas_h; row++) {
            uint32_t py = cy + row;
            if (py < self->y + client_top || py >= max_y) continue;
            const uint32_t* src_row = self->canvas_buf + (row * self->canvas_w);
            for (uint32_t col = 0U; col < self->canvas_w; col++) {
                uint32_t px = cx + col;
                if (px >= max_x) break;
                sys_draw_pixel(px, py, *(src_row + col));
            }
        }
    }

    draw_window_menubar_dropdown(self);
}

static bool handle_window_bars_click(Window* self, uint32_t mx, uint32_t my) {
    uint32_t top_y = self->y + ((self->tittel != NULL) ? 24U : 0U);

    if (self->menu_bar != NULL && self->menu_bar->active_menu_id != 0U) {
        WindowMenuBar* mb = self->menu_bar;
WindowMenu* active = mb->menus_head;
while (active != NULL && active->id != mb->active_menu_id) active = active->next;
if (active != NULL && active->items_head != NULL) {
uint32_t drop_x = self->x + active->x_offset;
uint32_t drop_y = top_y + mb->height;
uint32_t item_h = 22U;
uint32_t max_w  = 140U;
WindowMenuItem* it = active->items_head;
uint32_t count = 0;
while (it != NULL) {
uint32_t w = win_strlen(it->label) * 8U + 20U;
if (w > max_w) max_w = w;
count++;
it = it->next;
}
uint32_t total_h = count * item_h + 4U;
if (mx >= drop_x && mx < (drop_x + max_w) && my >= drop_y && my < (drop_y + total_h)) {
uint32_t idx = (my - (drop_y + 2U)) / item_h;
it = active->items_head;
uint32_t cur = 0;
while (it != NULL && cur < idx) { it = it->next; cur++; }
mb->active_menu_id = 0U;
window_manager_needs_update = true;
if (it != NULL && self->on_bar_event != NULL) {
                    self->on_bar_event(self, 4U, it->id);
                }
                return true;
}
}
}
if (self->menu_bar != NULL) {
WindowMenuBar* mb = self->menu_bar;
if (my >= top_y && my < (top_y + mb->height)) {
WindowMenu* m = mb->menus_head;
while (m != NULL) {
uint32_t mx0 = self->x + m->x_offset;
if (mx >= mx0 && mx < (mx0 + m->width)) {
mb->active_menu_id = (mb->active_menu_id == m->id) ? 0U : m->id;
window_manager_needs_update = true;
return true;
}
m = m->next;
}
mb->active_menu_id = 0U;
window_manager_needs_update = true;
return true;
}
if (mb->active_menu_id != 0U) {
mb->active_menu_id = 0U;
window_manager_needs_update = true;
}
top_y += mb->height;
}
if (self->tool_bar != NULL) {
WindowToolBar* tb = self->tool_bar;
if (my >= top_y && my < (top_y + tb->height)) {
WindowToolItem* it = tb->items_head;
while (it != NULL) {
uint32_t bx0 = self->x + it->x_offset;
if (mx >= bx0 && mx < (bx0 + it->width)) {
if (self->on_bar_event != NULL) {
                        self->on_bar_event(self, 5U, it->id);
                    }
                    return true;
}
it = it->next;
}
return true;
}
}
return false;
}
void default_window_mouse_down(Window* win, uint32_t mx, uint32_t my, uint32_t button) {
if (win == NULL || win->this == NULL) return;
Window* self = win->this;
if (my >= self->y && my < (self->y + 24)) {
uint32_t start_knapper_x = self->x + self->width - 60;
if (mx < start_knapper_x) {
extern bool is_dragging;
extern int32_t drag_offset_x;
extern int32_t drag_offset_y;
self->is_dragging = 1;
self->drag_offset_x = (int32_t)mx - (int32_t)self->x;
self->drag_offset_y = (int32_t)my - (int32_t)self->y;
is_dragging = true;
drag_offset_x = self->drag_offset_x;
drag_offset_y = self->drag_offset_y;
}
return;
}
if (button == 1U && handle_window_bars_click(self, mx, my)) {
return;
}
ChildNode* node_tmp = self->children_head;
while (node_tmp != NULL) {
if (node_tmp->type == CHILD_TYPE_WIDGET && node_tmp->ptr != NULL) {
Widget* w = (Widget*)node_tmp->ptr;
if (w->mouse_down != NULL) {
w->mouse_down(w, mx, my, button, self->x, self->y);
}
}
node_tmp = node_tmp->next;
}
}
void default_window_mouse_up(Window* win, uint32_t mx, uint32_t my, uint32_t button) {
(void)button;
if (win == NULL || win->this == NULL) return;
Window* self = win->this;
self->is_dragging = 0;
if (my >= self->y && my < (self->y + 24)) {
uint32_t start_knapper_x = self->x + self->width - 60;
if (mx >= start_knapper_x && mx <= (start_knapper_x + 16)) {
self->is_minimized = 1;
window_manager_needs_update = true;
return;
}
if (mx >= (start_knapper_x + 20) && mx <= (start_knapper_x + 36)) {
if (self->is_maximized) {
self->x = self->orig_x;
self->y = self->orig_y;
self->width = self->orig_width;
self->height = self->orig_height;
self->is_maximized = 0;
} else {
video_driver_t* vdrv = video_driver_get_active();
uint32_t screen_w = (vdrv != NULL && vdrv->width > 0) ? vdrv->width : 1024;
uint32_t screen_h = (vdrv != NULL && vdrv->height > 0) ? vdrv->height : 768;
self->orig_x = self->x;
self->orig_y = self->y;
self->orig_width = self->width;
self->orig_height = self->height;
self->x = 0;
self->y = 0;
self->width = screen_w;
self->height = (screen_h > 40) ? (screen_h - 40) : screen_h;
self->is_maximized = 1;
}
window_manager_needs_update = true;
return;
}
if (mx >= (start_knapper_x + 40) && mx <= (start_knapper_x + 56)) {
extern void window_manager_lukk_vindu_ved_peker(Window* win_ptr);
window_manager_lukk_vindu_ved_peker(self);
window_manager_needs_update = true;
return;
}
return;
}
ChildNode* node_tmp = self->children_head;
while (node_tmp != NULL) {
if (node_tmp->type == CHILD_TYPE_WIDGET && node_tmp->ptr != NULL) {
Widget* w = (Widget*)node_tmp->ptr;
if (w->mouse_up != NULL) {
w->mouse_up(w, mx, my, button, self->x, self->y);
}
}
node_tmp = node_tmp->next;
}
}
