/* =======================================================================
 * FILE: Include/StatusPanel.h
 * DESCRIPTION: Dynamisk og rekonfigurerbar StatusPanel-widget for CohaiOS.
 *              Støtter ekte PNG/ICO-ikoner via /Config/STATUS.CFG.
 * ======================================================================= */
#ifndef STATUSPANEL_H
#define STATUSPANEL_H

#include <stdint.h>
#include <stdbool.h>
#include "widget.h"
#include "window.h"

#define PANEL_POS_BOTTOM 0
#define PANEL_POS_TOP    1
#define PANEL_POS_LEFT   2
#define PANEL_POS_RIGHT  3

#define MAX_PANEL_APPS   12

typedef struct {
    char             visnings_navn[32];
    char             program_sti[64];
    char             ikon_sti[64];
    decoded_image_t* ikon;
    uint32_t         farge;
    bool             aktiv;
} PanelSnarvei;

/* Livssyklus og dynamisk konfigurasjon */
Widget* status_panel_load(const char* config_sti);
void    status_panel_unload(void);
bool    status_panel_reload_config(const char* config_sti);
void    status_panel_set_position(uint32_t ny_posisjon);

/* Standard Widget-metoder */
void    status_panel_widget_draw(Widget* self, uint32_t parent_x, uint32_t parent_y);
void    status_panel_widget_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);
void    status_panel_widget_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);

#endif /* STATUSPANEL_H */
