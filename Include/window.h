/* =======================================================================
 * COHAI-OS UNIVERSAL GRAPHICS ENGINE - WINDOW SYSTEM CONTRACT
 * Fil: Include/window.h
 * DESCRIPTION: Unified ChildNode contract + optional MenuBar, ToolBar, StatusBar.
 * ======================================================================= */

#ifndef WINDOW_H
#define WINDOW_H

#include <stdint.h>
#include <stdbool.h>
#include "widget.h"
#include "resource.h"

typedef struct decoded_image_t decoded_image_t;

typedef enum {
    CHILD_TYPE_WINDOW = 1,
    CHILD_TYPE_WIDGET = 2
} ChildType;

typedef struct Window Window;

typedef struct ChildNode {
    ChildType type;
    void* ptr;
    struct ChildNode* next;
} ChildNode;

/* =======================================================================
 * UNIVERSELLE VINDU-BARER (Initialiseres til NULL i default_window_init)
 * ======================================================================= */
typedef struct WindowMenuItem {
    uint32_t id;
    char*    label;
    struct WindowMenuItem* next;
} WindowMenuItem;

typedef struct WindowMenu {
    uint32_t id;
    char*    title;
    uint32_t x_offset;
    uint32_t width;
    WindowMenuItem* items_head;
    struct WindowMenu* next;
} WindowMenu;

typedef struct WindowMenuBar {
    uint32_t height;
    uint32_t bg_color;
    uint32_t fg_color;
    uint32_t active_bg;
    uint32_t active_menu_id;
    uint32_t next_id;
    WindowMenu* menus_head;
} WindowMenuBar;

typedef struct WindowToolItem {
    uint32_t id;
    char*    label;
    uint32_t bg_color;
    uint32_t fg_color;
    uint32_t x_offset;
    uint32_t width;
    struct WindowToolItem* next;
} WindowToolItem;

typedef struct WindowToolBar {
    uint32_t height;
    uint32_t bg_color;
    uint32_t next_id;
    WindowToolItem* items_head;
} WindowToolBar;

typedef struct WindowStatusBar {
    uint32_t height;
    uint32_t bg_color;
    uint32_t fg_color;
    char*    left_text;
    char*    right_text;
} WindowStatusBar;

/* Funksjonspeker-kontrakter for vindusmetoder */
typedef Window* (*WindowInitMethod)(Window* self, uint32_t x_pos, uint32_t y_pos, uint32_t w, uint32_t h, uint32_t farge, const char* t);
typedef void    (*WindowGenericMethod)(Window* self);
typedef void    (*WindowMouseMethod)(Window* self, uint32_t mx, uint32_t my, uint32_t button);
typedef void    (*WindowKeyMethod)(Window* self, uint32_t key_code, uint32_t modifiers);

struct Window {
    /* --- Data-medlemmer --- */
    uint32_t x, y, width, height;
    uint32_t orig_x, orig_y, orig_width, orig_height;
    uint32_t bakgrunns_farge;
    uint8_t  titlebar_opacity;
    const char* tittel;
    decoded_image_t* bakgrunns_bilde;

    WindowResource*  res;
    struct Window*   parent_window;
    ChildNode*       children_head;

    /* Valgfrie vindusbarer (NULL hvis programmet ikke trenger dem) */
    WindowMenuBar*   menu_bar;
    WindowToolBar*   tool_bar;
    WindowStatusBar* status_bar;

    /* Valgfritt offscreen-canvas (NULL hvis vinduet ikke trenger det) */
    uint32_t*        canvas_buf;
    uint32_t         canvas_x;
    uint32_t         canvas_y;
    uint32_t         canvas_w;
    uint32_t         canvas_h;
    uint32_t         owner_pid;
    void (*on_bar_event)(Window* win, uint32_t event_type, uint32_t item_id);

    int is_dragging;
    int drag_offset_x;
    int drag_offset_y;
    int is_minimized;
    int is_maximized;

    Window* this;

    /* --- Metoder (Funksjonspekere) --- */
    WindowInitMethod    init;
    WindowGenericMethod draw;
    WindowGenericMethod destroy;

    WindowMouseMethod   mouse_down;
    WindowMouseMethod   mouse_up;
    WindowMouseMethod   mouse_double;
    WindowKeyMethod     key_down;
    WindowKeyMethod     key_up;
    WindowKeyMethod     key_komb;
};

Window*  default_window_init(Window* win, uint32_t x_pos, uint32_t y_pos, uint32_t w, uint32_t h, uint32_t farge, const char* t);
void     default_window_draw(Window* win);
uint32_t window_get_client_top(const Window* win);
uint32_t window_get_client_bottom(const Window* win);

#endif /* WINDOW_H */
