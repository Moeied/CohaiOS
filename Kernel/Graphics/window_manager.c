/* =======================================================================
 * COHAI-OS WINDOW MANAGER CORE & RENDER ENGINE
 * Fil: Kernel/Graphics/window_manager.c
 * ======================================================================= */
#include "memory_manager.h"
#include "lib_loader.h"
#include "libimg.h"
#include "window_manager.h"
#include "display_manager.h"
#include "draw.h"
#include "memory_manager.h"
#include "input_manager.h"
#include "widget.h"
#include "debug_stop.h"
#include <stddef.h>
#include <stdbool.h>

extern uint32_t screen_width;
extern uint32_t screen_height;
extern uint32_t* backbuffer;
extern uint32_t totalt_ram_sider;

extern uint8_t* disk_read_program_pages(const char* filename, uint32_t* out_pages);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);

ProgramLink* vindus_liste_hode = NULL;
Window* aktivt_vindu = NULL;
volatile bool window_manager_needs_update = true;
volatile bool window_manager_mouse_moved = false;
Widget* window_manager_aktiv_widget = NULL;

bool is_dragging = false;
int32_t drag_offset_x = 0;
int32_t drag_offset_y = 0;

Desktop_t cohai_desktop;
static bool subsystem_ready = false;

void window_manager_update_cursor(int32_t new_x, int32_t new_y) {
    (void)new_x; (void)new_y;
    if (!subsystem_ready || !backbuffer) return;
    vga_backbuffer_flush();
}

static void window_manager_input_callback(input_event_t event) {
    static bool alt_pressed = false;
    if (event.scancode == 0x38) alt_pressed = true;
    else if (event.scancode == 0xB8) alt_pressed = false;

    if (event.type == EVENT_MOUSE_MOVE) {
        window_manager_mouse_moved = true;
        extern void window_manager_process_mouse_event(input_event_t ev);
        window_manager_process_mouse_event(event);
    } else if (event.type == EVENT_MOUSE_CLICK) {
        extern void window_manager_process_mouse_event(input_event_t ev);
        window_manager_process_mouse_event(event);
    } else if (event.type == EVENT_KEY_DOWN) {
        if (alt_pressed && event.scancode == 0x3E) {
            if (aktivt_vindu != NULL && aktivt_vindu != cohai_desktop.desktop_window) {
                extern void window_manager_lukk_vindu_ved_peker(Window* win_ptr);
                window_manager_lukk_vindu_ved_peker(aktivt_vindu);
                window_manager_needs_update = true;
            }
            return;
        }
        extern void window_manager_route_key(char ascii);
        window_manager_route_key(event.ascii);
    }
}

int window_manager_init_core(void) {
    vindus_liste_hode = NULL;
    aktivt_vindu      = NULL;
    subsystem_ready   = false;
    window_manager_aktiv_widget = NULL;
    is_dragging       = false;
    cohai_desktop.status_panel_widget = NULL;

    extern void image_manager_init(void);
    image_manager_init();

    extern bool input_subscribe(input_callback_t callback);
    input_subscribe(window_manager_input_callback);

    window_manager_needs_update = true;
    return 1;
}

void window_manager_render_system(void) {
    if (!backbuffer) return;

    /* 1. Rens den virtuelle flaten til ren kjerneblå */
    vga_backbuffer_clear(0xFF000055);

    /* 2. Tegn alle aktive vinduer (inkludert skrivebordet) */
    ProgramLink* tmp = vindus_liste_hode;
    while (tmp != NULL) {
        if (tmp->win != NULL && tmp->win->draw != NULL) {
            tmp->win->draw(tmp->win);
        }
        tmp = tmp->next;
    }

    /* 3. Tegn den dynamiske StatusPanel-widgeten øverst på skjermen */
    if (cohai_desktop.status_panel_widget != NULL) {
        widget_draw(cohai_desktop.status_panel_widget, 0, 0);
    }

    subsystem_ready = true;
    vga_backbuffer_flush();
}

/* Fjern wm_image_alloc og wm_image_free fra window_manager.c, og behold kun: */
decoded_image_t* window_manager_load_image(const char* filepath) {
    if (!filepath || *filepath == '\0') {
        if (cohai_desktop.desktop_window) cohai_desktop.desktop_window->bakgrunns_farge = 0x00AA0000;
        return NULL;
    }

    decoded_image_t* img = image_load_from_file(filepath);
    if (!img) {
        if (cohai_desktop.desktop_window) cohai_desktop.desktop_window->bakgrunns_farge = 0x00FFFFFF;
        return NULL;
    }
    return img;
}

bool window_manager_set_window_background(Window* win, const char* filepath) {
    if (!win || !filepath) return false;

    decoded_image_t* img = window_manager_load_image(filepath);
    if (!img) return false;

    if (win->bakgrunns_bilde != NULL) {
        image_free(win->bakgrunns_bilde);
    }
    win->bakgrunns_bilde = img;
    window_manager_needs_update = true;
    return true;
}

void window_manager_cycle_windows(void) {
    if (!vindus_liste_hode) return;

    /* Finn aktivt vindu eller forste programvindu (ikke desktop) */
    ProgramLink* curr = vindus_liste_hode;
    ProgramLink* active_node = NULL;
    ProgramLink* first_app = NULL;
    ProgramLink* next_app = NULL;
    bool passed_active = false;

    while (curr != NULL) {
        if (curr->win != NULL && curr->win != cohai_desktop.desktop_window) {
            if (!first_app) first_app = curr;
            if (passed_active && !next_app) next_app = curr;
            if (curr->win == aktivt_vindu) {
                active_node = curr;
                passed_active = true;
            }
        }
        curr = curr->next;
    }

    ProgramLink* target = next_app ? next_app : first_app;
    if (!target || !target->win) return;

    /* Flytt target bakerst i vindus_liste_hode slik at det tegnes overst */
    if (target->next != NULL) {
        ProgramLink* prev = NULL;
        ProgramLink* it = vindus_liste_hode;
        while (it != NULL && it != target) {
            prev = it;
            it = it->next;
        }
        if (it == target) {
            if (prev) prev->next = target->next;
            else vindus_liste_hode = target->next;
            target->next = NULL;
            ProgramLink* tail = vindus_liste_hode;
            if (!tail) {
                vindus_liste_hode = target;
            } else {
                while (tail->next != NULL) tail = tail->next;
                tail->next = target;
            }
        }
    }

    aktivt_vindu = target->win;
    window_manager_needs_update = true;
}
