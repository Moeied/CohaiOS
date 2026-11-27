/* =======================================================================
 * FILE: Include/statuspanel_abi.h
 * DESCRIPTION: ABI-kontrakt for dynamisk utbyttbare StatusPanel- og
 *              StartMenu-moduler (STATUSPNL.ELF og STARTMNU.ELF).
 * ======================================================================= */
#ifndef STATUSPANEL_ABI_H
#define STATUSPANEL_ABI_H

#include <stdint.h>
#include <stdbool.h>

#define STATUSPANEL_ABI_VERSION 1U
#define MAX_PANEL_SNARVEIER     12U

typedef struct {
    char     visnings_navn[32];
    char     program_sti[64];
    char     ikon_sti[64];
    void*    ikon_handle;
    uint32_t farge;
    bool     aktiv;
} panel_app_entry_t;

typedef struct {
    uint32_t          posisjon;        /* 0=bottom, 1=top, 2=left, 3=right */
    uint32_t          bakgrunnsfarge;
    uint32_t          tykkelse;
    uint8_t           panel_opacity;   /* 0..255 gjennomsiktighet på panelet */
    uint8_t           menu_opacity;    /* 0..255 gjennomsiktighet på startmenyen */
    bool              meny_aktiv;
    int               klikket_indeks;
    uint32_t          antall_apper;
    panel_app_entry_t apper[MAX_PANEL_SNARVEIER];
    void*             start_ikon_handle;
} panel_shared_state_t;

/* Tjenester kjernen injiserer inn i UI-modulene */
typedef struct {
    void     (*draw_rect)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge);
    void     (*draw_rect_alpha)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, uint8_t alpha);
    void     (*draw_rect_outline)(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge);
    void     (*draw_line)(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t farge);
    void     (*print_streng)(uint32_t x, uint32_t y, const char* str, uint32_t farge);
    void     (*print_tall)(uint32_t x, uint32_t y, uint32_t tall, uint32_t farge);
    void     (*draw_icon_scaled)(const void* img, uint32_t x, uint32_t y, uint32_t w, uint32_t h);
    uint32_t (*get_screen_width)(void);
    uint32_t (*get_screen_height)(void);
    int32_t  (*get_mouse_x)(void);
    int32_t  (*get_mouse_y)(void);
    uint64_t (*get_used_mem_kb)(void);
    uint64_t (*get_free_mem_mb)(void);

    /* Handlinger som modulen kan trigge i kjernen */
    void     (*launch_program)(const char* program_sti);
    void     (*open_settings)(void);
    void     (*reload_ui_modules)(void);
    void     (*shutdown_system)(void);
    void     (*request_redraw)(void);
    void     (*sync_widget_geometry)(void);
} statuspanel_host_api_t;

/* Grensesnitt som eksporteres av STARTMNU.ELF */
typedef struct {
    uint32_t abi_version;
    uint32_t struct_size;
    void (*bind_host)(const statuspanel_host_api_t* host, panel_shared_state_t* state);
    void (*draw_menu)(uint32_t bar_x, uint32_t bar_y, uint32_t bar_w, uint32_t bar_h);
    bool (*handle_mouse_down)(uint32_t mx, uint32_t my, uint32_t button,
                              uint32_t bar_x, uint32_t bar_y, uint32_t bar_w, uint32_t bar_h);
} startmenu_module_api_t;

/* Grensesnitt som eksporteres av STATUSPNL.ELF */
typedef struct {
    uint32_t abi_version;
    uint32_t struct_size;
    void (*bind_host)(const statuspanel_host_api_t* host,
                      panel_shared_state_t* state,
                      const startmenu_module_api_t* start_menu);
    void (*draw_panel)(void);
    void (*mouse_down)(uint32_t mx, uint32_t my, uint32_t button);
    void (*mouse_up)(uint32_t mx, uint32_t my, uint32_t button);
} statuspanel_module_api_t;

#endif /* STATUSPANEL_ABI_H */
