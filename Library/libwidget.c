#include "libwidget.h"
#include "shared_api.h"

extern volatile shared_bridge_t *boot_api_bridge;
extern void sjekk_og_initialiser_bro(void);

uint32_t widget_user_add_button(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tekst) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return 0;

    boot_api_bridge->gfx.x       = x;
    boot_api_bridge->gfx.y       = y;
    boot_api_bridge->gfx.size    = w;
    boot_api_bridge->gfx.y2      = h;
    boot_api_bridge->gfx.color   = farge;
    boot_api_bridge->gfx.str_ptr = ((uint64_t)(uintptr_t)tekst);

    uint32_t ret_id = 0;
    asm volatile ("int $0x80" : "=a"(ret_id) : "a"(7) : "memory");
    return ret_id;
}

uint32_t widget_user_add_checkbox(uint32_t x, uint32_t y, const char* label, bool checked) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return 0;

    boot_api_bridge->gfx.x       = x;
    boot_api_bridge->gfx.y       = y;
    boot_api_bridge->gfx.str_ptr = ((uint64_t)(uintptr_t)label);
    boot_api_bridge->gfx.y2      = checked ? 1 : 0;

    uint32_t ret_id = 0;
    asm volatile ("int $0x80" : "=a"(ret_id) : "a"(70) : "memory");
    return ret_id;
}

uint32_t widget_user_add_label(uint32_t x, uint32_t y, const char* text, uint32_t farge) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return 0;

    boot_api_bridge->gfx.x       = x;
    boot_api_bridge->gfx.y       = y;
    boot_api_bridge->gfx.color   = farge;
    boot_api_bridge->gfx.str_ptr = ((uint64_t)(uintptr_t)text);

    uint32_t ret_id = 0;
    asm volatile ("int $0x80" : "=a"(ret_id) : "a"(71) : "memory");
    return ret_id;
}

uint32_t widget_user_add_progressbar(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t val, uint32_t max_val, uint32_t fyll_farge) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return 0;

    boot_api_bridge->gfx.x       = x;
    boot_api_bridge->gfx.y       = y;
    boot_api_bridge->gfx.size    = w;
    boot_api_bridge->gfx.y2      = h;
    boot_api_bridge->gfx.color   = fyll_farge;

    uint32_t ret_id = 0;
    asm volatile ("int $0x80" : "=a"(ret_id) : "a"(72), "b"(val), "c"(max_val) : "memory");
    return ret_id;
}

void widget_user_set_progressbar(uint32_t widget_id, uint32_t new_val) {
    asm volatile ("int $0x80" : : "a"(74), "b"(widget_id), "c"(new_val) : "memory");
}

void widget_user_messagebox(const char* tittel, const char* melding, uint32_t mb_type, uint32_t buttons) {
    asm volatile ("int $0x80" : : "a"(73), "b"(((uint64_t)(uintptr_t)tittel)), "c"(((uint64_t)(uintptr_t)melding)), "d"(mb_type), "S"(buttons) : "memory");
}

void widget_user_dialog_custom(const char* tittel, const char* melding, uint32_t mb_type,
                               const char* btn1_label, uint32_t btn1_color,
                               const char* btn2_label, uint32_t btn2_color,
                               const char* btn3_label, uint32_t btn3_color) {
    sjekk_og_initialiser_bro();
    if (boot_api_bridge) {
        boot_api_bridge->gfx.color = btn1_color;
        boot_api_bridge->gfx.x     = btn2_color;
        boot_api_bridge->gfx.y     = btn3_color;
    }
    register uint64_t r8_b3 asm("r8") = (uint64_t)(uintptr_t)btn3_label;
    asm volatile ("int $0x80" : : "a"(91),
                  "b"((uint64_t)(uintptr_t)tittel),
                  "c"((uint64_t)(uintptr_t)melding),
                  "d"(mb_type),
                  "S"((uint64_t)(uintptr_t)btn1_label),
                  "D"((uint64_t)(uintptr_t)btn2_label),
                  "r"(r8_b3) : "memory");
}

uint32_t widget_user_get_clicked_id(void) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge || boot_api_bridge->io.win_event_type != 1) return 0;
    uint32_t id = boot_api_bridge->io.win_alloc_id;
    boot_api_bridge->io.win_event_type = 0;
    boot_api_bridge->io.win_alloc_id = 0;
    return id;
}

uint32_t widget_user_poll_event(uint32_t* out_widget_id) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge || boot_api_bridge->io.win_event_type == 0) {
        if (out_widget_id) *out_widget_id = 0;
        return WIDGET_EVENT_NONE;
    }

    uint32_t ev_type = boot_api_bridge->io.win_event_type;
    if (out_widget_id) *out_widget_id = boot_api_bridge->io.win_alloc_id;

    boot_api_bridge->io.win_event_type = 0;
    boot_api_bridge->io.win_alloc_id   = 0;
    return ev_type;
}

void widget_user_add_textbox(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const char* start_tekst) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return;

    boot_api_bridge->gfx.x       = x;
    boot_api_bridge->gfx.y       = y;
    boot_api_bridge->gfx.size    = w;
    boot_api_bridge->gfx.y2      = h;
    boot_api_bridge->gfx.color   = 0x00111111;
    boot_api_bridge->gfx.str_ptr = ((uint64_t)(uintptr_t)start_tekst);

    asm volatile ("int $0x80" : : "a"(8) : "memory");
}

void widget_textbox_put_char(char c) {
    asm volatile ("int $0x80" : : "a"(9), "b"((uint64_t)(uintptr_t)(uint8_t)c) : "memory");
}

void widget_textbox_print(const char* text) {
    if (!text) return;
    asm volatile ("int $0x80" : : "a"(18), "d"(((uint64_t)(uintptr_t)text)) : "memory");
}

void widget_textbox_clear(void) {
    asm volatile ("int $0x80" : : "a"(15) : "memory");
}

uint32_t widget_user_add_tree(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t bg_farge) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return 0;

    boot_api_bridge->gfx.x     = x;
    boot_api_bridge->gfx.y     = y;
    boot_api_bridge->gfx.size  = w;
    boot_api_bridge->gfx.y2    = h;
    boot_api_bridge->gfx.color = bg_farge;

    uint32_t ret_id = 0;
    asm volatile ("int $0x80" : "=a"(ret_id) : "a"(75) : "memory");
    return ret_id;
}

uint32_t widget_user_add_list(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t bg_farge) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return 0;

    boot_api_bridge->gfx.x     = x;
    boot_api_bridge->gfx.y     = y;
    boot_api_bridge->gfx.size  = w;
    boot_api_bridge->gfx.y2    = h;
    boot_api_bridge->gfx.color = bg_farge;

    uint32_t ret_id = 0;
    asm volatile ("int $0x80" : "=a"(ret_id) : "a"(76) : "memory");
    return ret_id;
}

int widget_user_tree_populate(uint32_t widget_id, const char* path) {
    if (widget_id == 0 || !path) return -1;
    int ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(77), "b"(widget_id), "c"(((uint64_t)(uintptr_t)path)) : "memory");
    return ret ? 0 : -1;
}

int widget_user_tree_get_selected(uint32_t widget_id, char* out_path, uint32_t max_len) {
    if (widget_id == 0 || !out_path || max_len == 0) return -1;
    int ret = -1;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(78), "b"(widget_id), "c"(((uint64_t)(uintptr_t)out_path)), "d"(max_len) : "memory");
    return ret;
}


void widget_user_get_window_size(uint32_t* out_w, uint32_t* out_h) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) {
        if (out_w) *out_w = 0;
        if (out_h) *out_h = 0;
        return;
    }
    if (out_w) *out_w = boot_api_bridge->io.win_width;
    if (out_h) *out_h = boot_api_bridge->io.win_height;
}

void widget_user_set_bounds(uint32_t widget_id, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return;

    boot_api_bridge->gfx.x    = x;
    boot_api_bridge->gfx.y    = y;
    boot_api_bridge->gfx.size = w;
    boot_api_bridge->gfx.y2   = h;

    asm volatile ("int $0x80" : : "a"(79), "b"(widget_id) : "memory");
}

void widget_user_set_text(uint32_t widget_id, const char* tekst) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge || !tekst) return;
    boot_api_bridge->gfx.str_ptr = ((uint64_t)(uintptr_t)tekst);
    asm volatile ("int $0x80" : : "a"(80), "b"(widget_id) : "memory");
}
int widget_user_attach_menubar(uint32_t bg_color, uint32_t fg_color) {
int ret = 0;
asm volatile ("int $0x80" : "=a"(ret) : "a"(81), "b"(bg_color), "c"(fg_color) : "memory");
return ret;
}
uint32_t widget_user_menubar_add_menu(const char* title) {
uint32_t id = 0;
asm volatile ("int $0x80" : "=a"(id) : "a"(82), "b"((uint64_t)(uintptr_t)title) : "memory");
return id;
}
uint32_t widget_user_menubar_add_item(uint32_t menu_id, const char* label) {
uint32_t id = 0;
asm volatile ("int $0x80" : "=a"(id) : "a"(83), "b"(menu_id), "c"((uint64_t)(uintptr_t)label) : "memory");
return id;
}
int widget_user_attach_toolbar(uint32_t bg_color) {
int ret = 0;
asm volatile ("int $0x80" : "=a"(ret) : "a"(84), "b"(bg_color) : "memory");
return ret;
}
uint32_t widget_user_toolbar_add_button(const char* label, uint32_t bg_color, uint32_t fg_color) {
    sjekk_og_initialiser_bro();
    if (boot_api_bridge) {
    }
    uint32_t id = 0;
    asm volatile ("int $0x80" : "=a"(id) : "a"(85), "b"((uint64_t)(uintptr_t)label), "c"(bg_color), "d"(fg_color) : "memory");
    return id;
}
int widget_user_attach_statusbar(uint32_t bg_color, uint32_t fg_color) {
int ret = 0;
asm volatile ("int $0x80" : "=a"(ret) : "a"(86), "b"(bg_color), "c"(fg_color) : "memory");
return ret;
}
void widget_user_statusbar_set_text(const char* left_text, const char* right_text) {
asm volatile ("int $0x80" : : "a"(87), "b"((uint64_t)(uintptr_t)left_text), "c"((uint64_t)(uintptr_t)right_text) : "memory");
}
void widget_user_get_client_bounds(uint32_t* out_top, uint32_t* out_bottom) {
asm volatile ("int $0x80" : : "a"(88), "b"((uint64_t)(uintptr_t)out_top), "c"((uint64_t)(uintptr_t)out_bottom) : "memory");
}

int widget_user_show_filedialog(const char* tittel, const char* start_dir, const char* default_filename, bool is_save) {
    long ret;
    __asm__ volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(89),
          "b"((uint64_t)(uintptr_t)tittel),
          "c"((uint64_t)(uintptr_t)start_dir),
          "d"((uint64_t)(uintptr_t)default_filename),
          "S"((uint64_t)(is_save ? 1 : 0))
        : "memory"
    );
    return (int)ret;
}

int widget_user_filedialog_get_path(char* out_path, uint32_t max_len) {
    if (!out_path || max_len == 0) return 0;
    long ret;
    __asm__ volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(90), "b"((uint64_t)(uintptr_t)out_path), "c"((uint64_t)max_len)
        : "memory"
    );
    return (int)ret;
}

void widget_user_password_dialog(const char* tittel, const char* melding) {
    sjekk_og_initialiser_bro();
    asm volatile ("int $0x80" : : "a"(94),
                  "b"((uint64_t)(uintptr_t)tittel),
                  "c"((uint64_t)(uintptr_t)melding) : "memory");
}


void widget_user_set_cursor(uint32_t cursor_type) {
    asm volatile("int $0x80" : : "a"(95ULL), "b"((uint64_t)cursor_type) : "memory");
}

void widget_user_set_custom_cursor(uint32_t w, uint32_t h, const uint32_t* argb_pixels) {
    asm volatile("int $0x80" : : "a"(96ULL), "b"((uint64_t)w), "c"((uint64_t)h), "d"((uint64_t)(uintptr_t)argb_pixels) : "memory");
}
