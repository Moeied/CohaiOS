#include "widget.h"
#include "draw.h"
#include "text.h"
#include <stddef.h>

/* ------------------------------------------------------------------
 *   1. STANDARD KLIKK-HÅNDTERING FOR EN TEKSTBOKS
 * ------------------------------------------------------------------*/
void default_widget_textbox_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    (void)button;
    if (self == NULL || self->this == NULL) return;
    Widget* obj = self->this;

    uint32_t abs_x = parent_x + obj->x;
    uint32_t abs_y = parent_y + obj->y;

    // Sjekk om klikket faktisk skjedde innenfor tekstboksens rammer
    if (mx >= abs_x && mx < (abs_x + obj->width) && my >= abs_y && my < (abs_y + obj->height)) {

        // 👑 AKTIVER DYNAMISK FOKUS: Sett denne tekstboksen som systemets aktive widget!
        extern void* window_manager_aktiv_widget;
        window_manager_aktiv_widget = (void*)obj;

        // Tving en skjermoppdatering så brukeren ser at cursoren dukker opp
        extern volatile bool window_manager_needs_update;
        window_manager_needs_update = true;
    }
}

/* ------------------------------------------------------------------
 *   2. UNIVERSELL METODE-VEIVISER (Bakoverkompatibilitet)
 * ------------------------------------------------------------------*/
void widget_draw(Widget* w, uint32_t parent_x, uint32_t parent_y) {
    if (w == NULL) return;

    // Hvis widgeten har en egen tildelt tegnemetode, bruk den!
    if (w->draw != NULL) {
        w->draw(w, parent_x, parent_y);
        return;
    }

    // Gammel fallback-logikk hvis metoden er NULL
    uint32_t absolutt_x = parent_x + w->x;
    uint32_t absolutt_y = parent_y + w->y;

    if (w->type == WIDGET_TYPE_BUTTON) {
        draw_rect(absolutt_x, absolutt_y, w->width, w->height, w->bakgrunns_farge);
        print_streng(absolutt_x + 10, absolutt_y + (w->height / 2) - 8, w->tekst, 0x00FFFFFF);
    }
    else if (w->type == WIDGET_TYPE_TEXTBOX) {
        widget_draw_textbox_multiline(w, parent_x, parent_y);
    }
}

// Multiline draw-serveren som du allerede har skrevet
void widget_draw_textbox_multiline(Widget* w, uint32_t parent_x, uint32_t parent_y) {
    if (w == NULL) return;
    uint32_t abs_x = parent_x + w->x;
    uint32_t abs_y = parent_y + w->y;

    bool dark_theme = (w->bakgrunns_farge != 0U && w->bakgrunns_farge != 0x00FFFFFFU);
    uint32_t bg_col = dark_theme ? w->bakgrunns_farge : 0x00FFFFFFU;
    uint32_t default_fg = dark_theme ? 0x00E2E8F0U : 0x00000000U;

    draw_rect(abs_x, abs_y, w->width, w->height, bg_col);
    draw_rect_outline(abs_x, abs_y, w->width, w->height, 0x00334155U);

    if (w->width <= 20 || w->height <= 20) return;

    uint32_t start_margin_x = abs_x + 8;
    uint32_t start_margin_y = abs_y + 8;
    uint32_t max_cols       = (w->width - 16) / 8;
    uint32_t max_rows       = (w->height - 16) / 16;
    if (max_cols == 0) max_cols = 1;
    if (max_rows == 0) max_rows = 1;

    /* Pass 1: Tell totalt antall visuelle linjer (ignorer usynlige stilkoder) */
    uint32_t total_lines = 1;
    uint32_t col = 0;
    const char* scan = w->input_tekst;
    while (scan != NULL && *scan != '\0') {
        if (*scan == '\x01' && *(scan + 1) != '\0') {
            char code = *(scan + 1);
            scan += 2;
            if (code == 'L' && *scan != '\0') scan++;
            else if (code == 'H') { total_lines++; col = 0; }
            continue;
        }
        if (*scan == '\n') {
            total_lines++;
            col = 0;
        } else {
            if (col >= max_cols) {
                total_lines++;
                col = 0;
            }
            col++;
        }
        scan++;
    }

    uint32_t skip_lines = (total_lines > max_rows) ? (total_lines - max_rows) : 0;

    /* Pass 2: Tegn de synlige linjene med farger, understrek og skillelinjer */
    uint32_t cur_line = 0;
    col = 0;
    uint32_t fg_color = default_fg;
    bool in_link = false;
    const char* str = w->input_tekst;

    while (str != NULL && *str != '\0') {
        if (*str == '\x01' && *(str + 1) != '\0') {
            char code = *(str + 1);
            str += 2;
            if (code == 'R')      { fg_color = default_fg; in_link = false; }
            else if (code == '1') { fg_color = dark_theme ? 0x00FFFFFFU : 0x000F172AU; }
            else if (code == '2') { fg_color = dark_theme ? 0x007DD3FCU : 0x000369A1U; }
            else if (code == '3') { fg_color = dark_theme ? 0x00BAE6FDU : 0x000284C7U; }
            else if (code == 'M') { fg_color = 0x0094A3B8U; }
            else if (code == 'L' && *str != '\0') {
                str++;
                in_link = true;
                fg_color = dark_theme ? 0x0038BDF8U : 0x001D4ED8U;
            } else if (code == 'l') {
                in_link = false;
                fg_color = default_fg;
            } else if (code == 'H') {
                if (cur_line >= skip_lines && (cur_line - skip_lines) < max_rows) {
                    uint32_t ly = start_margin_y + ((cur_line - skip_lines) * 16) + 7;
                    draw_rect(start_margin_x, ly, w->width - 16, 1, 0x00475569U);
                }
                cur_line++;
                col = 0;
            }
            continue;
        }

        if (*str == '\n') {
            cur_line++;
            col = 0;
        } else {
            if (col >= max_cols) {
                cur_line++;
                col = 0;
            }
            if (cur_line >= skip_lines && (cur_line - skip_lines) < max_rows) {
                uint32_t px = start_margin_x + (col * 8);
                uint32_t py = start_margin_y + ((cur_line - skip_lines) * 16);
                print_char(px, py, *str, fg_color);
                if (in_link) {
                    draw_rect(px, py + 13, 8, 1, fg_color);
                }
            }
            col++;
        }
        str++;
    }

    extern void* window_manager_aktiv_widget;
    if (window_manager_aktiv_widget == (void*)w) {
        if (col >= max_cols) {
            cur_line++;
            col = 0;
        }
        if (cur_line >= skip_lines && (cur_line - skip_lines) < max_rows) {
            uint32_t cx = start_margin_x + (col * 8);
            uint32_t cy = start_margin_y + ((cur_line - skip_lines) * 16);
            draw_rect(cx + 2, cy + 2, 2, 12, default_fg);
        }
    }
}
