#include "display_manager.h"
extern vbe_info_t vbe_info_block;
/* =======================================================================
 * COHAI-OS WINDOW INTERACTION & INPUT ROUTING
 * Fil: Kernel/Graphics/window_interaction.c
 * DESCRIPTION: Behandler mus, startmeny, dragging og koordinat-ruting via PID.
 * ======================================================================= */
#include "window_manager.h"
#include "input_manager.h"
#include "process.h"
#include "widget.h"
#include <stddef.h>

extern ProgramLink* vindus_liste_hode;
extern Window* aktivt_vindu;
extern bool is_dragging;
extern int32_t drag_offset_x;
extern int32_t drag_offset_y;

static void window_manager_handle_window_dragging(int32_t mx, int32_t my) {
    if (aktivt_vindu == NULL || !is_dragging) return;
    aktivt_vindu->x = mx - drag_offset_x;
    aktivt_vindu->y = my - drag_offset_y;
    extern volatile bool window_manager_needs_update;
    window_manager_needs_update = true;
}

void window_manager_process_mouse_event(input_event_t event) {
    int32_t mx = event.mouse_x;
    int32_t my = event.mouse_y;
    bool klikk_nede = event.left_button || event.right_button;
    uint32_t aktiv_knapp = event.right_button ? 2 : 1;

    static bool mus_var_nede_sist_runde = false;
    static Window* vindu_som_ble_trykket_ned = NULL;

    bool klikket_akkurat_naa = (event.type == EVENT_MOUSE_CLICK && klikk_nede && !mus_var_nede_sist_runde);
    bool sluppet_akkurat_naa = (event.type == EVENT_MOUSE_CLICK && !klikk_nede && mus_var_nede_sist_runde);

    /* HÅNDTER REN BEVEGELSE */
    if (event.type == EVENT_MOUSE_MOVE) {
        mus_var_nede_sist_runde = klikk_nede;
        if (klikk_nede && is_dragging && aktivt_vindu != NULL) {
            window_manager_handle_window_dragging(mx, my);
            return;
        }
        static bool var_over_panel = false;
        uint32_t sw_h = vbe_info_block.width;
        uint32_t sh_h = vbe_info_block.height;
        bool over_naa = (my >= (int32_t)sh_h - 68 || my <= 68 || mx <= 68 || mx >= (int32_t)sw_h - 68);
        if (over_naa || var_over_panel) {
            extern volatile bool window_manager_needs_update;
            window_manager_needs_update = true;
        }
        var_over_panel = over_naa;
        return;
    }

    mus_var_nede_sist_runde = klikk_nede;

    /* HÅNDTER DYNAMISK STATUSPANEL-WIDGET */
    Widget* panel = cohai_desktop.status_panel_widget;
    if (panel != NULL) {
        bool innenfor_panel = (mx >= (int32_t)panel->x && mx < (int32_t)(panel->x + panel->width) &&
        my >= (int32_t)panel->y && my < (int32_t)(panel->y + panel->height));

        if (sluppet_akkurat_naa && panel->mouse_up != NULL) {
            panel->mouse_up(panel, (uint32_t)mx, (uint32_t)my, aktiv_knapp, 0, 0);
        }

        if (innenfor_panel) {
            if (klikket_akkurat_naa && panel->mouse_down != NULL) {
                panel->mouse_down(panel, (uint32_t)mx, (uint32_t)my, aktiv_knapp, 0, 0);
            }
            return;
        } else if (klikket_akkurat_naa && panel->mouse_down != NULL) {
            /* Klikk utenfor panelet lukker eventuell åpen startmeny */
            panel->mouse_down(panel, (uint32_t)mx, (uint32_t)my, aktiv_knapp, 0, 0);
        }
    }

    /* HÅNDTER MUS-SLUPPET (RELEASED) FOR VINDUER */
    if (sluppet_akkurat_naa) {
        if (is_dragging) {
            is_dragging = false;
            if (aktivt_vindu != NULL) aktivt_vindu->is_dragging = 0;
            vindu_som_ble_trykket_ned = NULL;
            return;
        }

        if (aktivt_vindu != NULL) {
            if (mx >= (int32_t)aktivt_vindu->x && mx < (int32_t)(aktivt_vindu->x + aktivt_vindu->width) &&
                my >= (int32_t)aktivt_vindu->y && my < (int32_t)(aktivt_vindu->y + aktivt_vindu->height)) {
                if (aktivt_vindu->mouse_up != NULL) {
                    aktivt_vindu->mouse_up(aktivt_vindu, mx, my, aktiv_knapp);
                }
                }
        }
        vindu_som_ble_trykket_ned = NULL;
        return;
    }

    /* HÅNDTER MUS-TRYKKET (CLICKED) FOR VINDUER */
    if (klikket_akkurat_naa && !is_dragging && vindu_som_ble_trykket_ned == NULL) {
        ProgramLink* forrige = NULL;
        ProgramLink* gjeldende = vindus_liste_hode;
        ProgramLink* funnet_link = NULL;
        ProgramLink* funnet_link_forrige = NULL;

        while (gjeldende != NULL) {
            Window* w = gjeldende->win;
            if (w != NULL && !w->is_minimized) {
                if (mx >= (int32_t)w->x && mx < (int32_t)(w->x + w->width) &&
                    my >= (int32_t)w->y && my < (int32_t)(w->y + w->height)) {
                    funnet_link = gjeldende;
                funnet_link_forrige = forrige;
                    }
            }
            forrige = gjeldende;
            gjeldende = gjeldende->next;
        }

        if (funnet_link != NULL) {
            Window* w = funnet_link->win;
            vindu_som_ble_trykket_ned = w;
            aktivt_vindu = w;

            if (funnet_link->next != NULL) {
                if (funnet_link_forrige != NULL) funnet_link_forrige->next = funnet_link->next;
                else vindus_liste_hode = funnet_link->next;

                ProgramLink* hale = vindus_liste_hode;
                while (hale->next != NULL) hale = hale->next;
                hale->next = funnet_link;
                funnet_link->next = NULL;
            }

            if (w->mouse_down != NULL) w->mouse_down(w, mx, my, aktiv_knapp);

            uint32_t target_pid = funnet_link->pid;
            extern void scheduler_wake_thread_by_pid(uint32_t target_pid);
            scheduler_wake_thread_by_pid(target_pid);
            return;
        }
    }
}
