/* =======================================================================
 * COHAI-OS WINDOW LIFECYCLE MANAGEMENT
 * Fil: Kernel/Graphics/window_lifecycle.c
 * DESCRIPTION: Fødsel og død for GUI-vinduer basert på logiske PIDs.
 *              👑 PORTABELT DESIGN: Fullstendig integrert mot unike PIDs!
 * ======================================================================= */
#include "window_manager.h"
#include "memory_manager.h"
#include "scheduler.h"
#include "process.h"
#include <stddef.h>

extern ProgramLink* vindus_liste_hode;
extern Window* aktivt_vindu;
extern volatile bool window_manager_needs_update;

static bool lifecycle_tittel_er(const char* s1, const char* s2) {
    if (s1 == NULL || s2 == NULL) return false;
    while (*s1 && (*s1 == *s2)) { s1++; s2++; }
    return *s1 == *s2;
}

/**
 * @brief Oppretter et nytt GUI-vindu og knytter det til den aktive trådens PID.
 */
Window* window_manager_create_window(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel) {
    Window* new_window = (Window*)memory_manager_allocate(sizeof(Window));
    if (new_window == NULL) return NULL;

    default_window_init(new_window, x, y, w, h, farge, NULL);

    char* tittel_kopi = NULL;
    if (tittel != NULL) {
        uint32_t len = 0;
        while (tittel[len] != '\0') len++;
        tittel_kopi = (char*)memory_manager_allocate(len + 1);
        if (tittel_kopi != NULL) {
            for (uint32_t i = 0; i < len; i++) tittel_kopi[i] = tittel[i];
            tittel_kopi[len] = '\0';
            new_window->tittel = tittel_kopi;
        }
    }

    ProgramLink* ny_link = (ProgramLink*)memory_manager_allocate(sizeof(ProgramLink));
    if (ny_link == NULL) return NULL;

    ny_link->win = new_window;
    ny_link->program_navn = tittel_kopi;

    /* =======================================================================
     * 👑 SYNKRONISERT INTEGRASJON: Hent PID agnostisk fra scheduleren
     * ======================================================================= */
    /* Vi bruker din offisielle funksjon fra scheduler.c for å hente aktiv PID */
    extern uint32_t scheduler_get_current_pid(void);
    ny_link->pid = scheduler_get_current_pid();

    if (ny_link->pid == 0) {
        ny_link->pid = 1; /* Fallback til KERNEL_CORE (PID 1) under tidlig boot */
    }

    ny_link->next = NULL;

    if (vindus_liste_hode == NULL) {
        vindus_liste_hode = ny_link;
    } else {
        ProgramLink* tmp = vindus_liste_hode;
        while (tmp->next != NULL) tmp = tmp->next;
        tmp->next = ny_link;
    }

    aktivt_vindu = new_window;
    return new_window->this;
}

/**
 * @brief Lukker et vindu og sender et agnostisk draps-signal til prosessbehandleren basert på PID.
 */
void window_manager_lukk_vindu_ved_peker(Window* win_ptr) {
    if (win_ptr == NULL) return;

    extern void component_filedialog_notify_window_closed(Window* win_ptr);
    component_filedialog_notify_window_closed(win_ptr);

    extern Widget* window_manager_aktiv_widget;
    if (win_ptr->children_head != NULL && window_manager_aktiv_widget != NULL) {
        ChildNode* c_tmp = win_ptr->children_head;
        while (c_tmp != NULL) {
            if (c_tmp->type == CHILD_TYPE_WIDGET && c_tmp->ptr == (void*)window_manager_aktiv_widget) {
                window_manager_aktiv_widget = NULL;
                break;
            }
            c_tmp = c_tmp->next;
        }
    }

    ProgramLink* forrige = NULL;
    ProgramLink* gjeldende = vindus_liste_hode;

    while (gjeldende != NULL) {
        if (gjeldende->win == win_ptr) {
            /* 👑 RENT API: Vi leser vinduseierens ekte, unike PID direkte fra koblingen
             * uten noen form for skjulte eller problematiske register-oppslag! */
            uint32_t target_pid = gjeldende->pid;

            /* Send det agnostiske draps-signalet basert på PID over til kernel_main_loop */
            extern volatile uint32_t kjerne_pending_kill_pid;
            kjerne_pending_kill_pid = target_pid;

            if (forrige != NULL) forrige->next = gjeldende->next;
            else vindus_liste_hode = gjeldende->next;

            if (aktivt_vindu == win_ptr) {
                if (forrige != NULL) aktivt_vindu = forrige->win;
                else if (vindus_liste_hode != NULL) {
                    ProgramLink* hale = vindus_liste_hode;
                    while (hale->next != NULL) hale = hale->next;
                    aktivt_vindu = hale->win;
                } else aktivt_vindu = NULL;
            }

            /* Avansert To-Sone og Komponent Destruktor */
            ChildNode* child_curr = win_ptr->children_head;
            while (child_curr != NULL) {
                ChildNode* child_next = child_curr->next;
                if (child_curr->ptr != NULL) {
                    Widget* w = (Widget*)child_curr->ptr;
                    if (w->destroy != NULL) {
                        w->destroy(w);
                    } else {
                        if (w->type == 2) { /* WIDGET_TYPE_TEXTBOX */
                            if (w->ledetekst_buffer != NULL) memory_manager_free(w->ledetekst_buffer);
                            if (w->input_tekst != NULL) memory_manager_free(w->input_tekst);
                        }
                        memory_manager_free(child_curr->ptr);
                    }
                }
                memory_manager_free(child_curr);
                child_curr = child_next;
            }
            win_ptr->children_head = NULL;

            if (win_ptr->canvas_buf != NULL) {
                memory_manager_free(win_ptr->canvas_buf);
                win_ptr->canvas_buf = NULL;
            }
            if (win_ptr->tittel != NULL) memory_manager_free((void*)win_ptr->tittel);
            memory_manager_free(win_ptr);
            memory_manager_free(gjeldende);

            window_manager_needs_update = true;
            return;
        }
        forrige = gjeldende;
        gjeldende = gjeldende->next;
    }
}

bool window_manager_focus_window(const char* maaltittel) {
    if (!maaltittel || !vindus_liste_hode) return false;

    ProgramLink* gjeldende = vindus_liste_hode;
    while (gjeldende != NULL) {
        if (gjeldende->win && gjeldende->win->tittel &&
            lifecycle_tittel_er(gjeldende->win->tittel, maaltittel)) {
            gjeldende->win->is_minimized = false;
        aktivt_vindu = gjeldende->win;
        window_manager_needs_update = true;
        return true;
            }
            gjeldende = gjeldende->next;
    }

    return false;
}


