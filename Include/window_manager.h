/* =======================================================================
 * COHAI-OS UNIVERSAL GRAPHICS ENGINE - WINDOW MANAGER CONTRACT
 * Fil: Include/window_manager.h
 * DESCRIPTION: Extended with desktop window pointers for layered compositing.
 *              👑 PRIVILEGIE-AGNOSTISK: Strippet for CR3-registre, styres etter PID.
 * ======================================================================= */
#ifndef WINDOW_MANAGER_H
#define WINDOW_MANAGER_H

#include <stdint.h>
#include <stdbool.h>
#include "window.h"
#include "widget.h"
#include "image_decoder.h"

/* 👑 DET NYE LOGISKE VINDU-REGNSKAPET */
typedef struct ProgramLink {
    Window*             win;
    const char*         program_navn;
    uint32_t            pid;          /* 👑 REVOLUSJON: Erstattet cr3 med ren, logisk PID-identifikator! */
    struct ProgramLink* next;
} ProgramLink;

typedef struct {
    uint32_t bakgrunns_farge;
    Widget*  status_panel_widget;
    Window*  vindus_pool;
    int      antall_vinduer;
    Window*  desktop_window;
} Desktop_t;

extern Desktop_t cohai_desktop;
extern Window* aktivt_vindu;

void window_manager_init(void);
void window_manager_render_system(void);
void window_manager_handle_mouse_clicks(void);

/* Agnostisk utvidelse for dynamisk bakgrunnsstyring */
void window_manager_set_background_image(decoded_image_t* img);

Window* window_manager_create_window(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel);
void    window_manager_lukk_vindu_ved_peker(Window* win_ptr);
bool    window_manager_focus_window(const char* tittel);

decoded_image_t* window_manager_load_image(const char* filepath);
bool window_manager_set_window_background(Window* win, const char* filepath);

#endif /* WINDOW_MANAGER_H */
