/* =======================================================================
 * COHAI-OS COMPONENT ENGINE IMPLEMENTATION
 * Fil: Kernel/Graphics/component.c
 * DESCRIPTION: Fullstendig grafisk komponentmotor for CohaiOS Ring 0:
 *              - Knapper (Button) med 3D-kant, tilstander og klikkhåndtering
 *              - Avkrysningsbokser (CheckBox) med hake og tekst
 *              - Radioknapper (RadioButton) med sirkeltegning og gruppelogikk
 *              - Etiketter (Label) med støtte for flerlinjet tekst
 *              - Fremdriftslinjer (ProgressBar) med prosentindikator
 *              - Meldingsbokser (MessageBox) og Dialogbokser (Dialog)
 * ======================================================================= */

#include "component.h"
#include "window.h"
#include "window_manager.h"
#include "draw.h"
#include "text.h"
#include "memory_manager.h"
#include "display_manager.h"

extern volatile bool window_manager_needs_update;
extern vbe_info_t vbe_info_block;
extern Window* aktivt_vindu;
extern void window_manager_lukk_vindu_ved_peker(Window* win_ptr);

/* ------------------------------------------------------------------
 *   STATISKE HJELPEFUNKSJONER (Skjerm, strenger og farger)
 * ------------------------------------------------------------------*/

static uint32_t component_get_screen_w(void) {
    return vbe_info_block.width ? vbe_info_block.width : 1024;
}

static uint32_t component_get_screen_h(void) {
    return vbe_info_block.height ? vbe_info_block.height : 768;
}

static uint32_t kstr_len(const char* s) {
    if (!s) return 0;
    uint32_t len = 0;
    while (s[len] != '\0') len++;
    return len;
}

static char* kstr_dup(const char* s) {
    if (!s) return NULL;
    uint32_t len = kstr_len(s);
    char* copy = (char*)memory_manager_allocate(len + 1);
    if (!copy) return NULL;
    for (uint32_t i = 0; i < len; i++) copy[i] = s[i];
    copy[len] = '\0';
    return copy;
}

static inline uint32_t brighten_color(uint32_t color, int amount) {
    int r = (int)((color >> 16) & 0xFF) + amount;
    int g = (int)((color >> 8) & 0xFF) + amount;
    int b = (int)(color & 0xFF) + amount;
    if (r > 255) r = 255; else if (r < 0) r = 0;
    if (g > 255) g = 255; else if (g < 0) g = 0;
    if (b > 255) b = 255; else if (b < 0) b = 0;
    return (uint32_t)(((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b);
}

static inline uint32_t darken_color(uint32_t color, int amount) {
    return brighten_color(color, -amount);
}

static Widget* allocate_widget_zero(void) {
    Widget* w = (Widget*)memory_manager_allocate(sizeof(Widget));
    if (!w) return NULL;
    uint8_t* p = (uint8_t*)w;
    for (uint32_t i = 0; i < sizeof(Widget); i++) p[i] = 0;
    w->this = w;
    return w;
}

/* ------------------------------------------------------------------
 *   1. KNAPP-KOMPONENT (BUTTON)
 * ------------------------------------------------------------------*/

Widget* component_create_button(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                const char* tekst, uint32_t bakgrunn_farge,
                                WidgetActionCallback on_click) {
    Widget* btn = allocate_widget_zero();
    if (!btn) return NULL;

    btn->type            = WIDGET_TYPE_BUTTON;
    btn->x               = x;
    btn->y               = y;
    btn->width           = w ? w : 80;
    btn->height          = h ? h : 28;
    btn->bakgrunns_farge = bakgrunn_farge ? bakgrunn_farge : 0x001565C0;
    btn->forgrunns_farge = 0x00FFFFFF;
    btn->tekst           = kstr_dup(tekst);
    btn->state           = COMPONENT_STATE_NORMAL;
    btn->on_click        = on_click;

    btn->draw            = component_button_draw;
    btn->mouse_down      = component_button_mouse_down;
    btn->mouse_up        = component_button_mouse_up;
    btn->destroy         = component_destroy;

    return btn;
}

void component_button_draw(Widget* self, uint32_t parent_x, uint32_t parent_y) {
    if (!self) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    uint32_t w = self->width;
    uint32_t h = self->height;
    if (w < 4 || h < 4) return;

    uint32_t bg = self->bakgrunns_farge ? self->bakgrunns_farge : 0x001565C0;
    uint32_t fg = self->forgrunns_farge ? self->forgrunns_farge : 0x00FFFFFF;

    if (self->is_disabled) {
        bg = 0x00424242;
        fg = 0x00757575;
    } else if (self->is_pressed) {
        bg = darken_color(bg, 30);
    }

    /* Fyll innside */
    draw_rect(abs_x, abs_y, w, h, bg);

    /* 3D-kanttegning */
    if (self->is_disabled) {
        draw_rect_outline(abs_x, abs_y, w, h, 0x00303030);
    } else if (self->is_pressed) {
        /* Nedtrykt tilstand: Mørk skygge øverst/venstre, lys markering nederst/høyre */
        uint32_t shadow = darken_color(bg, 60);
        uint32_t light  = brighten_color(bg, 25);
        draw_line(abs_x, abs_y, abs_x + w - 1, abs_y, shadow);
        draw_line(abs_x, abs_y, abs_x, abs_y + h - 1, shadow);
        draw_line(abs_x + 1, abs_y + 1, abs_x + w - 2, abs_y + 1, shadow);
        draw_line(abs_x + 1, abs_y + 1, abs_x + 1, abs_y + h - 2, shadow);

        draw_line(abs_x, abs_y + h - 1, abs_x + w - 1, abs_y + h - 1, light);
        draw_line(abs_x + w - 1, abs_y, abs_x + w - 1, abs_y + h - 1, light);
    } else {
        /* Normal / Hover tilstand: Lys markering øverst/venstre, skygge nederst/høyre */
        uint32_t light  = brighten_color(bg, 40);
        uint32_t shadow = darken_color(bg, 50);
        uint32_t border = darken_color(bg, 70);

        draw_rect_outline(abs_x, abs_y, w, h, border);
        draw_line(abs_x + 1, abs_y + 1, abs_x + w - 2, abs_y + 1, light);
        draw_line(abs_x + 1, abs_y + 1, abs_x + 1, abs_y + h - 2, light);
        draw_line(abs_x + 1, abs_y + h - 2, abs_x + w - 2, abs_y + h - 2, shadow);
        draw_line(abs_x + w - 2, abs_y + 1, abs_x + w - 2, abs_y + h - 2, shadow);
    }

    /* Sentrert tekst */
    if (self->tekst != NULL) {
        uint32_t t_len = kstr_len(self->tekst);
        int32_t tx = (int32_t)abs_x + ((int32_t)w - (int32_t)(t_len * 8)) / 2;
        int32_t ty = (int32_t)abs_y + ((int32_t)h - 16) / 2;
        if (tx < (int32_t)abs_x + 4) tx = (int32_t)abs_x + 4;
        if (ty < (int32_t)abs_y + 2) ty = (int32_t)abs_y + 2;

        if (self->is_pressed && !self->is_disabled) {
            tx += 1;
            ty += 1;
        }
        print_streng((uint32_t)tx, (uint32_t)ty, self->tekst, fg);
    }
}

void component_button_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    if (!self || self->is_disabled || button != 1) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    if (mx >= abs_x && mx < abs_x + self->width && my >= abs_y && my < abs_y + self->height) {
        self->is_pressed = true;
        self->state = COMPONENT_STATE_PRESSED;
        window_manager_needs_update = true;
    }
}

void component_button_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    if (!self || self->is_disabled || button != 1) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    bool innenfor = (mx >= abs_x && mx < abs_x + self->width && my >= abs_y && my < abs_y + self->height);

    if (self->is_pressed) {
        self->is_pressed = false;
        self->state = COMPONENT_STATE_NORMAL;
        window_manager_needs_update = true;

        if (innenfor && self->on_click != NULL) {
            self->on_click(self, self->user_data);
        }
    } else if (innenfor && self->on_click != NULL) {
        /* Fallback hvis mouse_down ikke var routet */
        self->on_click(self, self->user_data);
    }
}

/* ------------------------------------------------------------------
 *   2. AVKRYSNINGSBOKS (CHECKBOX)
 * ------------------------------------------------------------------*/

Widget* component_create_checkbox(uint32_t x, uint32_t y, const char* label,
                                  bool checked, WidgetChangeCallback on_change) {
    Widget* cb = allocate_widget_zero();
    if (!cb) return NULL;

    uint32_t tlen = kstr_len(label);
    cb->type            = WIDGET_TYPE_CHECKBOX;
    cb->x               = x;
    cb->y               = y;
    cb->width           = 18 + (tlen * 8) + 6;
    cb->height          = 18;
    cb->bakgrunns_farge = 0x00FFFFFF;
    cb->forgrunns_farge = 0x00FFFFFF;
    cb->tekst           = kstr_dup(label);
    cb->checked         = checked;
    cb->on_change       = on_change;

    cb->draw            = component_checkbox_draw;
    cb->mouse_down      = component_checkbox_mouse_down;
    cb->mouse_up        = component_checkbox_mouse_up;
    cb->destroy         = component_destroy;

    return cb;
}

void component_checkbox_draw(Widget* self, uint32_t parent_x, uint32_t parent_y) {
    if (!self) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    uint32_t box_y = abs_y + ((self->height > 14) ? (self->height - 14) / 2 : 0);

    /* Tegn 14x14 boks med hvit bakgrunn og innfelt 3D-kant */
    draw_rect(abs_x, box_y, 14, 14, 0x00FFFFFF);
    draw_line(abs_x, box_y, abs_x + 13, box_y, 0x00424242);
    draw_line(abs_x, box_y, abs_x, box_y + 13, 0x00424242);
    draw_line(abs_x, box_y + 13, abs_x + 13, box_y + 13, 0x00E0E0E0);
    draw_line(abs_x + 13, box_y, abs_x + 13, box_y + 13, 0x00E0E0E0);

    /* Hvis aktiv, tegn hake */
    if (self->checked) {
        uint32_t chk_col = self->is_disabled ? 0x00757575 : 0x001565C0;
        draw_line((int32_t)abs_x + 3, (int32_t)box_y + 6, (int32_t)abs_x + 5, (int32_t)box_y + 9, chk_col);
        draw_line((int32_t)abs_x + 3, (int32_t)box_y + 7, (int32_t)abs_x + 5, (int32_t)box_y + 10, chk_col);
        draw_line((int32_t)abs_x + 5, (int32_t)box_y + 9, (int32_t)abs_x + 10, (int32_t)box_y + 4, chk_col);
        draw_line((int32_t)abs_x + 5, (int32_t)box_y + 10, (int32_t)abs_x + 10, (int32_t)box_y + 5, chk_col);
    }

    /* Etikettekst */
    if (self->tekst != NULL) {
        uint32_t fg = self->is_disabled ? 0x00757575 : (self->forgrunns_farge ? self->forgrunns_farge : 0x00FFFFFF);
        uint32_t ty = abs_y + ((self->height > 16) ? (self->height - 16) / 2 : 0);
        print_streng(abs_x + 18, ty, self->tekst, fg);
    }
}

void component_checkbox_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    (void)button;
    if (!self || self->is_disabled) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    if (mx >= abs_x && mx < abs_x + self->width && my >= abs_y && my < abs_y + self->height) {
        self->is_pressed = true;
    }
}

void component_checkbox_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    (void)button;
    if (!self || self->is_disabled) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    bool innenfor = (mx >= abs_x && mx < abs_x + self->width && my >= abs_y && my < abs_y + self->height);

    if (innenfor) {
        self->checked = !self->checked;
        self->is_pressed = false;
        window_manager_needs_update = true;

        if (self->on_change != NULL) {
            self->on_change(self, self->checked, self->user_data);
        }
    } else {
        self->is_pressed = false;
    }
}

/* ------------------------------------------------------------------
 *   3. RADIOKNAPP (RADIOBUTTON)
 * ------------------------------------------------------------------*/

Widget* component_create_radio(uint32_t x, uint32_t y, const char* label,
                               uint32_t group_id, bool checked,
                               WidgetChangeCallback on_change) {
    Widget* rb = allocate_widget_zero();
    if (!rb) return NULL;

    uint32_t tlen = kstr_len(label);
    rb->type            = WIDGET_TYPE_RADIO;
    rb->x               = x;
    rb->y               = y;
    rb->width           = 18 + (tlen * 8) + 6;
    rb->height          = 18;
    rb->bakgrunns_farge = 0x00FFFFFF;
    rb->forgrunns_farge = 0x00FFFFFF;
    rb->tekst           = kstr_dup(label);
    rb->checked         = checked;
    rb->group_id        = group_id;
    rb->on_change       = on_change;

    rb->draw            = component_radio_draw;
    rb->mouse_down      = component_radio_mouse_down;
    rb->mouse_up        = component_radio_mouse_up;
    rb->destroy         = component_destroy;

    return rb;
}

void component_radio_draw(Widget* self, uint32_t parent_x, uint32_t parent_y) {
    if (!self) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;

    int32_t xc = (int32_t)abs_x + 7;
    int32_t yc = (int32_t)abs_y + (int32_t)(self->height / 2);

    /* Hvit fylt sirkel med mørk omriss */
    draw_circle_filled(xc, yc, 6, 0x00FFFFFF);
    draw_circle(xc, yc, 6, 0x00424242);

    /* Aktiv prikk */
    if (self->checked) {
        uint32_t dot_col = self->is_disabled ? 0x00757575 : 0x001565C0;
        draw_circle_filled(xc, yc, 3, dot_col);
    }

    /* Etikettekst */
    if (self->tekst != NULL) {
        uint32_t fg = self->is_disabled ? 0x00757575 : (self->forgrunns_farge ? self->forgrunns_farge : 0x00FFFFFF);
        uint32_t ty = abs_y + ((self->height > 16) ? (self->height - 16) / 2 : 0);
        print_streng(abs_x + 18, ty, self->tekst, fg);
    }
}

void component_radio_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    (void)button;
    if (!self || self->is_disabled) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    if (mx >= abs_x && mx < abs_x + self->width && my >= abs_y && my < abs_y + self->height) {
        self->is_pressed = true;
    }
}

void component_radio_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    (void)button;
    if (!self || self->is_disabled) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    bool innenfor = (mx >= abs_x && mx < abs_x + self->width && my >= abs_y && my < abs_y + self->height);

    if (innenfor && !self->checked) {
        component_radio_group_select(self->parent_window, self->group_id, self);
    }
    self->is_pressed = false;
}

void component_radio_group_select(struct Window* win, uint32_t group_id, Widget* selected_radio) {
    if (!win) {
        if (selected_radio) {
            selected_radio->checked = true;
            if (selected_radio->on_change != NULL) {
                selected_radio->on_change(selected_radio, true, selected_radio->user_data);
            }
        }
        window_manager_needs_update = true;
        return;
    }

    ChildNode* node = win->children_head;
    while (node != NULL) {
        if (node->type == CHILD_TYPE_WIDGET && node->ptr != NULL) {
            Widget* w = (Widget*)node->ptr;
            if (w->type == WIDGET_TYPE_RADIO && w->group_id == group_id) {
                bool old_val = w->checked;
                if (w == selected_radio) {
                    w->checked = true;
                    if (!old_val && w->on_change != NULL) {
                        w->on_change(w, true, w->user_data);
                    }
                } else {
                    w->checked = false;
                    if (old_val && w->on_change != NULL) {
                        w->on_change(w, false, w->user_data);
                    }
                }
            }
        }
        node = node->next;
    }
    window_manager_needs_update = true;
}

/* ------------------------------------------------------------------
 *   4. ETIKETT (LABEL)
 * ------------------------------------------------------------------*/

Widget* component_create_label(uint32_t x, uint32_t y, const char* text,
                               uint32_t tekst_farge, bool transparent) {
    Widget* lbl = allocate_widget_zero();
    if (!lbl) return NULL;

    uint32_t tlen = kstr_len(text);
    lbl->type            = WIDGET_TYPE_LABEL;
    lbl->x               = x;
    lbl->y               = y;
    lbl->width           = tlen * 8;
    lbl->height          = 16;
    lbl->forgrunns_farge = tekst_farge ? tekst_farge : 0x00FFFFFF;
    lbl->transparent_bg  = transparent;
    lbl->tekst           = kstr_dup(text);

    lbl->draw            = component_label_draw;
    lbl->destroy         = component_destroy;

    return lbl;
}

void component_label_draw(Widget* self, uint32_t parent_x, uint32_t parent_y) {
    if (!self || self->tekst == NULL) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;

    if (!self->transparent_bg && self->bakgrunns_farge != 0) {
        draw_rect(abs_x, abs_y, self->width, self->height, self->bakgrunns_farge);
    }

    uint32_t fg = self->is_disabled ? 0x00757575 : (self->forgrunns_farge ? self->forgrunns_farge : 0x00FFFFFF);

    /* Håndter flerlinjet tekst delt opp med '\n' */
    const char* str = self->tekst;
    uint32_t cur_y = abs_y;
    char line_buf[128];
    uint32_t lidx = 0;

    for (uint32_t i = 0; str[i] != '\0'; i++) {
        if (str[i] == '\n') {
            line_buf[lidx] = '\0';
            print_streng(abs_x, cur_y, line_buf, fg);
            cur_y += 18;
            lidx = 0;
        } else {
            if (lidx < 127) {
                line_buf[lidx++] = str[i];
            }
        }
    }
    if (lidx > 0) {
        line_buf[lidx] = '\0';
        print_streng(abs_x, cur_y, line_buf, fg);
    }
}

/* ------------------------------------------------------------------
 *   5. FREMDRIFTSLINJE (PROGRESSBAR)
 * ------------------------------------------------------------------*/

Widget* component_create_progressbar(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                     uint32_t init_val, uint32_t max_val,
                                     uint32_t fyll_farge) {
    Widget* pb = allocate_widget_zero();
    if (!pb) return NULL;

    pb->type            = WIDGET_TYPE_PROGRESSBAR;
    pb->x               = x;
    pb->y               = y;
    pb->width           = w ? w : 160;
    pb->height          = h ? h : 20;
    pb->value           = init_val;
    pb->max_value       = max_val ? max_val : 100;
    pb->bakgrunns_farge = fyll_farge ? fyll_farge : 0x004CAF50;
    pb->forgrunns_farge = 0x00FFFFFF;

    pb->draw            = component_progressbar_draw;
    pb->destroy         = component_destroy;

    return pb;
}

void component_progressbar_draw(Widget* self, uint32_t parent_x, uint32_t parent_y) {
    if (!self) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    uint32_t w = self->width;
    uint32_t h = self->height;
    if (w < 6 || h < 6) return;

    /* Bakgrunnsspor og ramme */
    draw_rect(abs_x, abs_y, w, h, 0x00212121);
    draw_rect_outline(abs_x, abs_y, w, h, 0x00616161);

    uint32_t max_v = self->max_value ? self->max_value : 100;
    uint32_t val = (self->value > max_v) ? max_v : self->value;
    uint32_t inner_w = w - 4;
    uint32_t fill_w = (inner_w * val) / max_v;
    uint32_t fc = self->bakgrunns_farge ? self->bakgrunns_farge : 0x004CAF50;

    if (fill_w > 0) {
        draw_rect(abs_x + 2, abs_y + 2, fill_w, h - 4, fc);
    }

    /* Prosentvisning sentrert */
    char pct_str[16];
    uint32_t pct = (val * 100) / max_v;
    int pidx = 0;
    if (pct >= 100) {
        pct_str[pidx++] = '1';
        pct_str[pidx++] = '0';
        pct_str[pidx++] = '0';
    } else if (pct >= 10) {
        pct_str[pidx++] = (char)('0' + (pct / 10));
        pct_str[pidx++] = (char)('0' + (pct % 10));
    } else {
        pct_str[pidx++] = (char)('0' + pct);
    }
    pct_str[pidx++] = '%';
    pct_str[pidx] = '\0';

    int32_t tx = (int32_t)abs_x + ((int32_t)w - (int32_t)(pidx * 8)) / 2;
    int32_t ty = (int32_t)abs_y + ((int32_t)h - 16) / 2;
    if (tx >= (int32_t)abs_x && ty >= (int32_t)abs_y) {
        print_streng((uint32_t)tx, (uint32_t)ty, pct_str, self->forgrunns_farge ? self->forgrunns_farge : 0x00FFFFFF);
    }
}

/* ------------------------------------------------------------------
 *   6. GENERELLE KOMPONENTMETODER & DESTRUKTOR
 * ------------------------------------------------------------------*/

void component_set_text(Widget* w, const char* text) {
    if (!w) return;
    if (w->tekst != NULL) {
        memory_manager_free((void*)w->tekst);
        w->tekst = NULL;
    }
    w->tekst = kstr_dup(text);
    if (w->type == WIDGET_TYPE_LABEL) {
        w->width = kstr_len(w->tekst) * 8;
    } else if (w->type == WIDGET_TYPE_CHECKBOX || w->type == WIDGET_TYPE_RADIO) {
        w->width = 18 + (kstr_len(w->tekst) * 8) + 6;
    }
    window_manager_needs_update = true;
}

void component_set_enabled(Widget* w, bool enabled) {
    if (!w) return;
    w->is_disabled = !enabled;
    w->state = enabled ? COMPONENT_STATE_NORMAL : COMPONENT_STATE_DISABLED;
    window_manager_needs_update = true;
}

void component_set_checked(Widget* w, bool checked) {
    if (!w) return;
    w->checked = checked;
    if (w->type == WIDGET_TYPE_RADIO && checked && w->parent_window != NULL) {
        component_radio_group_select(w->parent_window, w->group_id, w);
    }
    window_manager_needs_update = true;
}

void component_set_progress(Widget* w, uint32_t value) {
    if (!w || w->type != WIDGET_TYPE_PROGRESSBAR) return;
    uint32_t max_v = w->max_value ? w->max_value : 100;
    w->value = (value > max_v) ? max_v : value;
    window_manager_needs_update = true;
}

void component_destroy(Widget* self) {
    if (!self) return;
    if (self->type == WIDGET_TYPE_TREE || self->type == WIDGET_TYPE_LIST) {
        component_tree_clear(self);
    }
    if (self->tekst != NULL) {
        memory_manager_free((void*)self->tekst);
        self->tekst = NULL;
    }
    if (self->ledetekst_buffer != NULL) {
        memory_manager_free(self->ledetekst_buffer);
        self->ledetekst_buffer = NULL;
    }
    if (self->input_tekst != NULL) {
        memory_manager_free(self->input_tekst);
        self->input_tekst = NULL;
    }
    memory_manager_free(self);
}

/* ------------------------------------------------------------------
 *   7. VINDU-INTEGRASJON (window_add_widget / window_remove_widget)
 * ------------------------------------------------------------------*/

bool window_add_widget(Window* win, Widget* w) {
    if (!win || !w) return false;

    ChildNode* node = (ChildNode*)memory_manager_allocate(sizeof(ChildNode));
    if (!node) return false;

    node->type = CHILD_TYPE_WIDGET;
    node->ptr  = (void*)w;
    node->next = NULL;

    w->parent_window = win;

    if (win->children_head == NULL) {
        win->children_head = node;
    } else {
        ChildNode* curr = win->children_head;
        while (curr->next != NULL) curr = curr->next;
        curr->next = node;
    }

    window_manager_needs_update = true;
    return true;
}

bool window_remove_widget(Window* win, Widget* w) {
    if (!win || !w || win->children_head == NULL) return false;

    ChildNode* prev = NULL;
    ChildNode* curr = win->children_head;

    while (curr != NULL) {
        if (curr->ptr == (void*)w) {
            if (prev != NULL) prev->next = curr->next;
            else win->children_head = curr->next;

            memory_manager_free(curr);
            w->parent_window = NULL;

            window_manager_needs_update = true;
            return true;
        }
        prev = curr;
        curr = curr->next;
    }
    return false;
}

/* ------------------------------------------------------------------
 *   8. MELDINGSBOKSER OG DIALOGER
 * ------------------------------------------------------------------*/

typedef struct {
    Window*             win;
    uint32_t            button_id;
    MessageBoxCallback  on_mb_result;
    DialogCallback      on_dlg_result;
    void*               user_data;
} DialogButtonContext;

static Window* g_mb_prev_win = NULL;
static void component_close_modal_window(Window* win) {
    if (!win) return;
    extern Widget* window_manager_aktiv_widget;
    extern ProgramLink* vindus_liste_hode;
    window_manager_aktiv_widget = NULL;

    Window* next_focus = g_mb_prev_win;
    g_mb_prev_win = NULL;

    ProgramLink* prev_l = NULL;
    ProgramLink* cur_l = vindus_liste_hode;
    while (cur_l != NULL) {
        if (cur_l->win == win) {
            if (prev_l != NULL) prev_l->next = cur_l->next;
            else vindus_liste_hode = cur_l->next;
            memory_manager_free(cur_l);
            break;
        }
        if (!next_focus && cur_l->win != NULL && cur_l->win != win) {
            next_focus = cur_l->win;
        }
        prev_l = cur_l;
        cur_l = cur_l->next;
    }

    win->is_minimized = 1;
    win->width = 0;
    win->height = 0;

    if (next_focus != NULL && next_focus != win) {
        if (next_focus->menu_bar != NULL) {
            next_focus->menu_bar->active_menu_id = 0U;
        }
        ProgramLink* fp = NULL;
        ProgramLink* fc = vindus_liste_hode;
        while (fc != NULL) {
            if (fc->win == next_focus) {
                if (fc->next != NULL) {
                    if (fp) fp->next = fc->next;
                    else vindus_liste_hode = fc->next;
                    fc->next = NULL;
                    ProgramLink* ft = vindus_liste_hode;
                    if (!ft) vindus_liste_hode = fc;
                    else { while (ft->next) ft = ft->next; ft->next = fc; }
                }
                break;
            }
            fp = fc;
            fc = fc->next;
        }
        aktivt_vindu = next_focus;
    }
    window_manager_needs_update = true;
}
static void dlg_btn_action(Widget* self, void* user_data) {
    (void)self;
    DialogButtonContext* ctx = (DialogButtonContext*)user_data;
    if (!ctx) return;

    uint32_t res             = ctx->button_id;
    Window*  win             = ctx->win;
    MessageBoxCallback mb_cb = ctx->on_mb_result;
    DialogCallback dlg_cb    = ctx->on_dlg_result;
    void*    udata           = ctx->user_data;

    memory_manager_free(ctx);

    if (mb_cb != NULL) {
        mb_cb(res, udata);
    }
    if (dlg_cb != NULL) {
        dlg_cb(res, win, udata);
    }

    if (win != NULL) {
        component_close_modal_window(win);
    }
}

Window* component_messagebox_create(const char* tittel, const char* melding,
                                    uint32_t mb_type, uint32_t buttons,
                                    MessageBoxCallback on_result, void* user_data) {
    uint32_t sw = component_get_screen_w();
    uint32_t sh = component_get_screen_h();

    uint32_t dlg_w = 380;
    uint32_t dlg_h = 170;
    uint32_t dlg_x = (sw > dlg_w) ? (sw - dlg_w) / 2 : 50;
    uint32_t dlg_y = (sh > dlg_h) ? (sh - dlg_h) / 2 : 50;

    const char* win_title = tittel ? tittel : "Melding";
    g_mb_prev_win = aktivt_vindu;
    Window* win = window_manager_create_window(dlg_x, dlg_y, dlg_w, dlg_h, 0x00263238, win_title);
    if (!win) return NULL;

    /* Type-indikator / Ikon */
    const char* type_str = "[ INFO ]";
    uint32_t type_col = 0x002196F3;
    if (mb_type == MB_TYPE_WARNING) {
        type_str = "[ ADVARSEL ]";
        type_col = 0x00FFC107;
    } else if (mb_type == MB_TYPE_ERROR) {
        type_str = "[ FEIL ]";
        type_col = 0x00F44336;
    }

    Widget* lbl_type = component_create_label(20, 34, type_str, type_col, true);
    if (lbl_type) window_add_widget(win, lbl_type);

    /* Meldingstekst med automatisk linjebryting (word-wrap) */
    const char* msg_ptr = melding ? melding : "";
    uint32_t cur_y = 56U;
    uint32_t max_chars = (dlg_w - 40U) / 8U;
    if (max_chars < 20U) max_chars = 20U;

    while (*msg_ptr != '\0') {
        while (*msg_ptr == ' ') msg_ptr++;
        if (*msg_ptr == '\0') break;
        if (*msg_ptr == '\n') { msg_ptr++; cur_y += 16U; continue; }

        uint32_t take = 0;
        uint32_t last_space = 0;
        while (msg_ptr[take] != '\0' && msg_ptr[take] != '\n' && take < max_chars) {
            if (msg_ptr[take] == ' ') last_space = take;
            take++;
        }
        if (msg_ptr[take] != '\0' && msg_ptr[take] != '\n' && last_space > 0U) {
            take = last_space;
        }
        char* line_buf = (char*)memory_manager_allocate(take + 1U);
        if (line_buf) {
            for (uint32_t k = 0; k < take; k++) line_buf[k] = msg_ptr[k];
            line_buf[take] = '\0';
            Widget* lbl_line = component_create_label(20U, cur_y, line_buf, 0x00FFFFFFU, true);
            if (lbl_line) window_add_widget(win, lbl_line);
        }
        msg_ptr += take;
        if (*msg_ptr == '\n' || *msg_ptr == ' ') msg_ptr++;
        cur_y += 16U;
    }

    if (cur_y + 52U > dlg_h) {
        dlg_h = cur_y + 52U;
        win->height = dlg_h;
        win->y = (sh > dlg_h) ? (sh - dlg_h) / 2U : 20U;
    }

    /* Knapper basert pa buttons-flagg */
    uint32_t btn_y = dlg_h - 44U;

    if (buttons == MB_OK) {
        DialogButtonContext* ctx_ok = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_ok) {
            ctx_ok->win = win;
            ctx_ok->button_id = ID_OK;
            ctx_ok->on_mb_result = on_result;
            ctx_ok->on_dlg_result = NULL;
            ctx_ok->user_data = user_data;

            Widget* b_ok = component_create_button((dlg_w - 84) / 2, btn_y, 84, 28, "OK", 0x001565C0, dlg_btn_action);
            if (b_ok) {
                b_ok->user_data = ctx_ok;
                window_add_widget(win, b_ok);
            }
        }
    } else if (buttons == MB_YESNOCANCEL) {
        DialogButtonContext* ctx_yes = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_yes) {
            ctx_yes->win = win;
            ctx_yes->button_id = ID_YES;
            ctx_yes->on_mb_result = on_result;
            ctx_yes->on_dlg_result = NULL;
            ctx_yes->user_data = user_data;
            Widget* b_yes = component_create_button(dlg_w - 278, btn_y, 82, 28, "Lagre", 0x002E7D32, dlg_btn_action);
            if (b_yes) { b_yes->user_data = ctx_yes; window_add_widget(win, b_yes); }
        }
        DialogButtonContext* ctx_no = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_no) {
            ctx_no->win = win;
            ctx_no->button_id = ID_NO;
            ctx_no->on_mb_result = on_result;
            ctx_no->on_dlg_result = NULL;
            ctx_no->user_data = user_data;
            Widget* b_no = component_create_button(dlg_w - 188, btn_y, 82, 28, "Forkast", 0x00C62828, dlg_btn_action);
            if (b_no) { b_no->user_data = ctx_no; window_add_widget(win, b_no); }
        }
        DialogButtonContext* ctx_can = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_can) {
            ctx_can->win = win;
            ctx_can->button_id = ID_CANCEL;
            ctx_can->on_mb_result = on_result;
            ctx_can->on_dlg_result = NULL;
            ctx_can->user_data = user_data;
            Widget* b_can = component_create_button(dlg_w - 98, btn_y, 80, 28, "Avbryt", 0x0064748B, dlg_btn_action);
            if (b_can) { b_can->user_data = ctx_can; window_add_widget(win, b_can); }
        }
    } else if (buttons == MB_OKCANCEL) {
        DialogButtonContext* ctx_ok = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_ok) {
            ctx_ok->win = win;
            ctx_ok->button_id = ID_OK;
            ctx_ok->on_mb_result = on_result;
            ctx_ok->on_dlg_result = NULL;
            ctx_ok->user_data = user_data;

            Widget* b_ok = component_create_button(dlg_w - 188, btn_y, 80, 28, "OK", 0x001565C0, dlg_btn_action);
            if (b_ok) {
                b_ok->user_data = ctx_ok;
                window_add_widget(win, b_ok);
            }
        }

        DialogButtonContext* ctx_can = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_can) {
            ctx_can->win = win;
            ctx_can->button_id = ID_CANCEL;
            ctx_can->on_mb_result = on_result;
            ctx_can->on_dlg_result = NULL;
            ctx_can->user_data = user_data;

            Widget* b_can = component_create_button(dlg_w - 98, btn_y, 80, 28, "Avbryt", 0x00757575, dlg_btn_action);
            if (b_can) {
                b_can->user_data = ctx_can;
                window_add_widget(win, b_can);
            }
        }
    } else if (buttons == MB_YESNO) {
        DialogButtonContext* ctx_yes = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_yes) {
            ctx_yes->win = win;
            ctx_yes->button_id = ID_YES;
            ctx_yes->on_mb_result = on_result;
            ctx_yes->on_dlg_result = NULL;
            ctx_yes->user_data = user_data;

            Widget* b_yes = component_create_button(dlg_w - 188, btn_y, 80, 28, "Ja", 0x002E7D32, dlg_btn_action);
            if (b_yes) {
                b_yes->user_data = ctx_yes;
                window_add_widget(win, b_yes);
            }
        }

        DialogButtonContext* ctx_no = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_no) {
            ctx_no->win = win;
            ctx_no->button_id = ID_NO;
            ctx_no->on_mb_result = on_result;
            ctx_no->on_dlg_result = NULL;
            ctx_no->user_data = user_data;

            Widget* b_no = component_create_button(dlg_w - 98, btn_y, 80, 28, "Nei", 0x00C62828, dlg_btn_action);
            if (b_no) {
                b_no->user_data = ctx_no;
                window_add_widget(win, b_no);
            }
        }
    }

    window_manager_needs_update = true;
    return win;
}

struct Window* component_messagebox_custom_create(const char* tittel, const char* melding,
                                                 uint32_t mb_type,
                                                 const char* btn1_label, uint32_t btn1_color,
                                                 const char* btn2_label, uint32_t btn2_color,
                                                 const char* btn3_label, uint32_t btn3_color,
                                                 MessageBoxCallback on_result, void* user_data) {
    Window* win = component_messagebox_create(tittel, melding, mb_type, 0U, on_result, user_data);
    if (!win) return NULL;

    const char* labels[2 + 1] = { btn1_label, btn2_label, btn3_label };
    uint32_t    colors[2 + 1] = {
        btn1_color ? btn1_color : 0x001565C0U,
        btn2_color ? btn2_color : 0x0064748BU,
        btn3_color ? btn3_color : 0x004C566AU
    };
    uint32_t widths[2 + 1] = { 0U, 0U, 0U };
    uint32_t total_w = 0U;
    uint32_t count = 0U;

    for (uint32_t i = 0; i < 3U; i++) {
        if (labels[i] != NULL && *(labels[i]) != '\0') {
            uint32_t len = 0U;
            while (labels[i][len] != '\0') len++;
            uint32_t bw = len * 8U + 26U;
            if (bw < 80U) bw = 80U;
            widths[i] = bw;
            total_w += bw;
            count++;
        }
    }
    if (count > 1U) total_w += (count - 1U) * 10U;

    uint32_t dlg_w = win->width;
    uint32_t btn_y = win->height - 44U;
    uint32_t cur_x = (dlg_w > total_w + 18U) ? (dlg_w - total_w - 18U) : 18U;

    for (uint32_t i = 0; i < 3U; i++) {
        if (widths[i] == 0U) continue;
        DialogButtonContext* ctx = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx) {
            ctx->win = win;
            ctx->button_id = i + 1U;
            ctx->on_mb_result = on_result;
            ctx->on_dlg_result = NULL;
            ctx->user_data = user_data;

            uint32_t slen = 0U;
            while (labels[i][slen] != '\0') slen++;
            char* k_lbl = (char*)memory_manager_allocate(slen + 1U);
            if (k_lbl) {
                for (uint32_t k = 0U; k <= slen; k++) k_lbl[k] = labels[i][k];
            }
            Widget* b = component_create_button(cur_x, btn_y, widths[i], 28U, k_lbl ? k_lbl : labels[i], colors[i], dlg_btn_action);
            if (b) {
                b->user_data = ctx;
                window_add_widget(win, b);
            }
        }
        cur_x += widths[i] + 10U;
    }

    window_manager_needs_update = true;
    return win;
}


Window* component_dialog_create(const char* tittel, uint32_t w, uint32_t h,
                                uint32_t buttons, DialogCallback on_result,
                                void* user_data) {
    uint32_t sw = component_get_screen_w();
    uint32_t sh = component_get_screen_h();

    uint32_t dlg_w = (w > 200) ? w : 400;
    uint32_t dlg_h = (h > 150) ? h : 300;
    uint32_t dlg_x = (sw > dlg_w) ? (sw - dlg_w) / 2 : 50;
    uint32_t dlg_y = (sh > dlg_h) ? (sh - dlg_h) / 2 : 50;

    const char* win_title = tittel ? tittel : "Dialog";
    Window* win = window_manager_create_window(dlg_x, dlg_y, dlg_w, dlg_h, 0x00212121, win_title);
    if (!win) return NULL;

    uint32_t btn_y = dlg_h - 40;

    if (buttons == MB_OK) {
        DialogButtonContext* ctx = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx) {
            ctx->win = win;
            ctx->button_id = ID_OK;
            ctx->on_mb_result = NULL;
            ctx->on_dlg_result = on_result;
            ctx->user_data = user_data;

            Widget* b_ok = component_create_button(dlg_w - 96, btn_y, 80, 28, "OK", 0x001565C0, dlg_btn_action);
            if (b_ok) {
                b_ok->user_data = ctx;
                window_add_widget(win, b_ok);
            }
        }
    } else if (buttons == MB_OKCANCEL) {
        DialogButtonContext* ctx_ok = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_ok) {
            ctx_ok->win = win;
            ctx_ok->button_id = ID_OK;
            ctx_ok->on_mb_result = NULL;
            ctx_ok->on_dlg_result = on_result;
            ctx_ok->user_data = user_data;

            Widget* b_ok = component_create_button(dlg_w - 186, btn_y, 80, 28, "OK", 0x001565C0, dlg_btn_action);
            if (b_ok) {
                b_ok->user_data = ctx_ok;
                window_add_widget(win, b_ok);
            }
        }

        DialogButtonContext* ctx_can = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_can) {
            ctx_can->win = win;
            ctx_can->button_id = ID_CANCEL;
            ctx_can->on_mb_result = NULL;
            ctx_can->on_dlg_result = on_result;
            ctx_can->user_data = user_data;

            Widget* b_can = component_create_button(dlg_w - 96, btn_y, 80, 28, "Avbryt", 0x00757575, dlg_btn_action);
            if (b_can) {
                b_can->user_data = ctx_can;
                window_add_widget(win, b_can);
            }
        }
    } else if (buttons == MB_YESNO) {
        DialogButtonContext* ctx_yes = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_yes) {
            ctx_yes->win = win;
            ctx_yes->button_id = ID_YES;
            ctx_yes->on_mb_result = NULL;
            ctx_yes->on_dlg_result = on_result;
            ctx_yes->user_data = user_data;

            Widget* b_yes = component_create_button(dlg_w - 186, btn_y, 80, 28, "Ja", 0x002E7D32, dlg_btn_action);
            if (b_yes) {
                b_yes->user_data = ctx_yes;
                window_add_widget(win, b_yes);
            }
        }

        DialogButtonContext* ctx_no = (DialogButtonContext*)memory_manager_allocate(sizeof(DialogButtonContext));
        if (ctx_no) {
            ctx_no->win = win;
            ctx_no->button_id = ID_NO;
            ctx_no->on_mb_result = NULL;
            ctx_no->on_dlg_result = on_result;
            ctx_no->user_data = user_data;

            Widget* b_no = component_create_button(dlg_w - 96, btn_y, 80, 28, "Nei", 0x00C62828, dlg_btn_action);
            if (b_no) {
                b_no->user_data = ctx_no;
                window_add_widget(win, b_no);
            }
        }
    }

    window_manager_needs_update = true;
    return win;
}

/* ==================================================================
 *   9. LIST- OG TREEVIEW-MOTOR (FLINT & HIERARKIER)
 * ================================================================== */

typedef bool (*TreeNodeVisitor)(TreeNode* node, uint32_t visible_index, void* ctx);

static bool traverse_visible_nodes(TreeNode* node, uint32_t* current_index, TreeNodeVisitor visitor, void* ctx) {
    if (!node) return false;

    bool stop = visitor(node, *current_index, ctx);
    (*current_index)++;
    if (stop) return true;

    if (node->is_expanded && node->first_child != NULL) {
        TreeNode* child = node->first_child;
        while (child != NULL) {
            if (traverse_visible_nodes(child, current_index, visitor, ctx)) {
                return true;
            }
            child = child->next_sibling;
        }
    }
    return false;
}

static void iterate_visible_tree(Widget* tree, TreeNodeVisitor visitor, void* ctx) {
    if (!tree || !tree->tree_root) return;
    uint32_t current_index = 0;
    TreeNode* root = tree->tree_root;
    while (root != NULL) {
        if (traverse_visible_nodes(root, &current_index, visitor, ctx)) {
            break;
        }
        root = root->next_sibling;
    }
}

static bool tree_count_visitor(TreeNode* node, uint32_t visible_index, void* ctx) {
    (void)node;
    uint32_t* cnt = (uint32_t*)ctx;
    *cnt = visible_index + 1;
    return false;
}

static uint32_t component_tree_get_total_visible(Widget* tree) {
    uint32_t total = 0;
    iterate_visible_tree(tree, tree_count_visitor, &total);
    return total;
}

typedef struct {
    uint32_t  target_index;
    TreeNode* found_node;
} TreeFindCtx;

static bool tree_find_visitor(TreeNode* node, uint32_t visible_index, void* ctx) {
    TreeFindCtx* fctx = (TreeFindCtx*)ctx;
    if (visible_index == fctx->target_index) {
        fctx->found_node = node;
        return true;
    }
    return false;
}

static TreeNode* component_tree_get_node_by_visible_index(Widget* tree, uint32_t target_index) {
    TreeFindCtx ctx;
    ctx.target_index = target_index;
    ctx.found_node   = NULL;
    iterate_visible_tree(tree, tree_find_visitor, &ctx);
    return ctx.found_node;
}

static void free_tree_node_recursive(TreeNode* node) {
    if (!node) return;
    TreeNode* child = node->first_child;
    while (child != NULL) {
        TreeNode* next = child->next_sibling;
        free_tree_node_recursive(child);
        child = next;
    }
    if (node->text != NULL) {
        memory_manager_free(node->text);
        node->text = NULL;
    }
    memory_manager_free(node);
}

void component_tree_clear(Widget* tree) {
    if (!tree) return;
    TreeNode* curr = tree->tree_root;
    while (curr != NULL) {
        TreeNode* next = curr->next_sibling;
        free_tree_node_recursive(curr);
        curr = next;
    }
    tree->tree_root     = NULL;
    tree->selected_node = NULL;
    tree->scroll_offset = 0;
    tree->total_items   = 0;
    window_manager_needs_update = true;
}

TreeNode* component_tree_add_node(Widget* tree, TreeNode* parent, const char* text,
                                  bool is_folder, void* user_data) {
    if (!tree) return NULL;

    TreeNode* node = (TreeNode*)memory_manager_allocate(sizeof(TreeNode));
    if (!node) return NULL;

    uint8_t* p = (uint8_t*)node;
    for (uint32_t i = 0; i < sizeof(TreeNode); i++) p[i] = 0;

    node->text        = kstr_dup(text);
    node->is_folder   = is_folder;
    node->is_expanded = false;
    node->user_data   = user_data;

    if (parent == NULL) {
        node->parent = NULL;
        node->depth  = 0;
        if (tree->tree_root == NULL) {
            tree->tree_root = node;
        } else {
            TreeNode* last = tree->tree_root;
            while (last->next_sibling != NULL) last = last->next_sibling;
            last->next_sibling = node;
            node->prev_sibling = last;
        }
    } else {
        node->parent = parent;
        node->depth  = parent->depth + 1;
        if (parent->first_child == NULL) {
            parent->first_child = node;
        } else {
            TreeNode* last = parent->first_child;
            while (last->next_sibling != NULL) last = last->next_sibling;
            last->next_sibling = node;
            node->prev_sibling = last;
        }
    }

    tree->total_items++;
    window_manager_needs_update = true;
    return node;
}

TreeNode* component_list_add_item(Widget* list, const char* text, void* user_data) {
    return component_tree_add_node(list, NULL, text, false, user_data);
}

void component_tree_remove_node(Widget* tree, TreeNode* node) {
    if (!tree || !node) return;

    if (tree->selected_node == node) {
        tree->selected_node = NULL;
    }

    /* Frigjør fra søskenkjeden */
    if (node->prev_sibling != NULL) {
        node->prev_sibling->next_sibling = node->next_sibling;
    } else {
        if (node->parent != NULL) {
            node->parent->first_child = node->next_sibling;
        } else {
            tree->tree_root = node->next_sibling;
        }
    }
    if (node->next_sibling != NULL) {
        node->next_sibling->prev_sibling = node->prev_sibling;
    }

    node->next_sibling = NULL;
    node->prev_sibling = NULL;
    free_tree_node_recursive(node);

    if (tree->total_items > 0) tree->total_items--;
    window_manager_needs_update = true;
}

void component_tree_set_expanded(Widget* tree, TreeNode* node, bool expanded) {
    if (!tree || !node || !node->is_folder) return;
    node->is_expanded = expanded;
    if (tree->on_tree_toggle != NULL) {
        tree->on_tree_toggle(tree, node, expanded, tree->user_data);
    }
    window_manager_needs_update = true;
}

void component_tree_select_node(Widget* tree, TreeNode* node) {
    if (!tree) return;
    tree->selected_node = node;
    if (tree->on_tree_select != NULL) {
        tree->on_tree_select(tree, node, tree->user_data);
    }
    window_manager_needs_update = true;
}

TreeNode* component_tree_get_selected(Widget* tree) {
    if (!tree) return NULL;
    return tree->selected_node;
}

const char* component_tree_node_get_text(TreeNode* node) {
    if (!node) return NULL;
    return node->text;
}

void* component_tree_node_get_data(TreeNode* node) {
    if (!node) return NULL;
    return node->user_data;
}

Widget* component_create_list(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                              TreeNodeSelectCallback on_select) {
    Widget* list = allocate_widget_zero();
    if (!list) return NULL;

    list->type            = WIDGET_TYPE_LIST;
    list->x               = x;
    list->y               = y;
    list->width           = w ? w : 200;
    list->height          = h ? h : 180;
    list->bakgrunns_farge = 0x001A1A1A;
    list->forgrunns_farge = 0x00FFFFFF;
    list->item_height     = 20;
    list->scroll_offset   = 0;
    list->on_tree_select  = on_select;

    list->draw            = component_tree_draw;
    list->mouse_down      = component_tree_mouse_down;
    list->mouse_up        = component_tree_mouse_up;
    list->destroy         = component_destroy;

    return list;
}

Widget* component_create_tree(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                              TreeNodeSelectCallback on_select) {
    Widget* tree = allocate_widget_zero();
    if (!tree) return NULL;

    tree->type            = WIDGET_TYPE_TREE;
    tree->x               = x;
    tree->y               = y;
    tree->width           = w ? w : 240;
    tree->height          = h ? h : 220;
    tree->bakgrunns_farge = 0x001A1A1A;
    tree->forgrunns_farge = 0x00FFFFFF;
    tree->item_height     = 20;
    tree->scroll_offset   = 0;
    tree->on_tree_select  = on_select;

    tree->draw            = component_tree_draw;
    tree->mouse_down      = component_tree_mouse_down;
    tree->mouse_up        = component_tree_mouse_up;
    tree->destroy         = component_destroy;

    return tree;
}

typedef struct {
    Widget*  tree;
    uint32_t abs_x;
    uint32_t abs_y;
    uint32_t row_w;
    uint32_t item_h;
    uint32_t scroll_off;
    uint32_t max_rows;
    uint32_t rendered_count;
} TreeDrawCtx;

static bool tree_draw_visitor(TreeNode* node, uint32_t visible_index, void* ctx) {
    TreeDrawCtx* dctx = (TreeDrawCtx*)ctx;
    if (visible_index < dctx->scroll_off) {
        return false;
    }
    if (dctx->rendered_count >= dctx->max_rows) {
        return true;
    }

    uint32_t row_y = dctx->abs_y + 2 + (dctx->rendered_count * dctx->item_h);
    Widget* tree = dctx->tree;
    bool is_selected = (node == tree->selected_node);

    /* 1. Radbakgrunn */
    if (is_selected) {
        draw_rect(dctx->abs_x + 2, row_y, dctx->row_w, dctx->item_h - 1, 0x001565C0);
    } else {
        uint32_t row_bg = (visible_index % 2 == 1) ? 0x00212121 : 0x001A1A1A;
        draw_rect(dctx->abs_x + 2, row_y, dctx->row_w, dctx->item_h - 1, row_bg);
    }

    /* 2. Indentering */
    uint32_t indent_x = dctx->abs_x + 4 + (node->depth * 16);
    uint32_t text_x = indent_x;

    /* 3. Foldere og filer */
    if (node->is_folder) {
        uint32_t box_y = row_y + ((dctx->item_h > 11) ? (dctx->item_h - 11) / 2 : 2);
        draw_rect(indent_x, box_y, 11, 11, 0x002D3748);
        draw_rect_outline(indent_x, box_y, 11, 11, 0x00718096);

        /* Minusstrek [-] */
        draw_line((int32_t)indent_x + 2, (int32_t)box_y + 5, (int32_t)indent_x + 8, (int32_t)box_y + 5, 0x00FFFFFF);
        if (!node->is_expanded) {
            /* Plussstrek [+] */
            draw_line((int32_t)indent_x + 5, (int32_t)box_y + 2, (int32_t)indent_x + 5, (int32_t)box_y + 8, 0x00FFFFFF);
        }
        text_x = indent_x + 16;
    } else {
        /* Fil / listeelement kulepunkt */
        uint32_t dot_y = row_y + (dctx->item_h / 2);
        draw_circle_filled((int32_t)indent_x + 5, (int32_t)dot_y, 2, is_selected ? 0x00FFFFFF : 0x0064B5F6);
        text_x = indent_x + 14;
    }

    /* 4. Tekst */
    if (node->text != NULL) {
        uint32_t fg = is_selected ? 0x00FFFFFF : (node->is_folder ? 0x00FFD54F : 0x00E0E0E0);
        uint32_t ty = row_y + ((dctx->item_h > 16) ? (dctx->item_h - 16) / 2 : 0);
        print_streng(text_x, ty, node->text, fg);
    }

    dctx->rendered_count++;
    return false;
}

void component_tree_draw(Widget* self, uint32_t parent_x, uint32_t parent_y) {
    if (!self) return;
    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    uint32_t w = self->width;
    uint32_t h = self->height;
    if (w < 20 || h < 20) return;

    /* Sunken bakgrunn og 3D-ramme */
    uint32_t bg = self->bakgrunns_farge ? self->bakgrunns_farge : 0x001A1A1A;
    draw_rect(abs_x, abs_y, w, h, bg);

    /* 3D Sunken ramme */
    draw_line(abs_x, abs_y, abs_x + w - 1, abs_y, 0x00111111);
    draw_line(abs_x, abs_y, abs_x, abs_y + h - 1, 0x00111111);
    draw_line(abs_x, abs_y + h - 1, abs_x + w - 1, abs_y + h - 1, 0x00424242);
    draw_line(abs_x + w - 1, abs_y, abs_x + w - 1, abs_y + h - 1, 0x00424242);

    uint32_t item_h = self->item_height ? self->item_height : 20;
    uint32_t max_rows = (h > 4) ? (h - 4) / item_h : 1;
    uint32_t total_vis = component_tree_get_total_visible(self);
    bool has_scrollbar = (total_vis > max_rows);
    uint32_t max_scroll = has_scrollbar ? (total_vis - max_rows) : 0;

    if (self->scroll_offset > max_scroll) {
        self->scroll_offset = max_scroll;
    }

    uint32_t row_w = has_scrollbar ? (w - 18) : (w - 4);

    TreeDrawCtx dctx;
    dctx.tree           = self;
    dctx.abs_x          = abs_x;
    dctx.abs_y          = abs_y;
    dctx.row_w          = row_w;
    dctx.item_h         = item_h;
    dctx.scroll_off     = self->scroll_offset;
    dctx.max_rows       = max_rows;
    dctx.rendered_count = 0;

    iterate_visible_tree(self, tree_draw_visitor, &dctx);

    /* Tegn scrollbar hvis nødvendig */
    if (has_scrollbar) {
        uint32_t sb_x = abs_x + w - 16;
        draw_rect(sb_x, abs_y + 2, 14, h - 4, 0x00262626);
        draw_rect_outline(sb_x, abs_y + 2, 14, h - 4, 0x003A3A3A);

        /* Opp-pilknapp */
        draw_rect(sb_x, abs_y + 2, 14, 14, 0x00333333);
        draw_line(sb_x + 7, abs_y + 5, sb_x + 3, abs_y + 11, 0x00FFFFFF);
        draw_line(sb_x + 7, abs_y + 5, sb_x + 11, abs_y + 11, 0x00FFFFFF);
        draw_line(sb_x + 4, abs_y + 11, sb_x + 10, abs_y + 11, 0x00FFFFFF);

        /* Ned-pilknapp */
        uint32_t down_y = abs_y + h - 16;
        draw_rect(sb_x, down_y, 14, 14, 0x00333333);
        draw_line(sb_x + 3, down_y + 4, sb_x + 11, down_y + 4, 0x00FFFFFF);
        draw_line(sb_x + 3, down_y + 4, sb_x + 7, down_y + 10, 0x00FFFFFF);
        draw_line(sb_x + 11, down_y + 4, sb_x + 7, down_y + 10, 0x00FFFFFF);

        /* Scrollbar glider (thumb) */
        uint32_t track_h = (h > 36) ? (h - 36) : 1;
        uint32_t thumb_h = (max_rows * track_h) / total_vis;
        if (thumb_h < 12) thumb_h = 12;
        if (thumb_h > track_h) thumb_h = track_h;

        uint32_t thumb_y = abs_y + 18;
        if (max_scroll > 0) {
            thumb_y += (self->scroll_offset * (track_h - thumb_h)) / max_scroll;
        }

        draw_rect(sb_x + 1, thumb_y, 12, thumb_h, 0x00555555);
        draw_rect_outline(sb_x + 1, thumb_y, 12, thumb_h, 0x00757575);
    }
}

void component_tree_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    (void)mx; (void)my; (void)button; (void)parent_x; (void)parent_y;
    if (!self || self->is_disabled) return;
    self->is_pressed = true;
}

void component_tree_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    if (!self || self->is_disabled || button != 1) return;
    self->is_pressed = false;

    uint32_t abs_x = parent_x + self->x;
    uint32_t abs_y = parent_y + self->y;
    if (mx < abs_x || mx >= abs_x + self->width || my < abs_y || my >= abs_y + self->height) return;

    uint32_t item_h = self->item_height ? self->item_height : 20;
    uint32_t max_rows = (self->height > 4) ? (self->height - 4) / item_h : 1;
    uint32_t total_vis = component_tree_get_total_visible(self);
    bool has_scrollbar = (total_vis > max_rows);
    uint32_t max_scroll = has_scrollbar ? (total_vis - max_rows) : 0;

    /* Klikk i rullefeltet til høyre */
    if (has_scrollbar && mx >= (abs_x + self->width - 16)) {
        if (my < abs_y + 18) {
            /* Opp-knapp */
            if (self->scroll_offset > 0) self->scroll_offset--;
        } else if (my >= abs_y + self->height - 18) {
            /* Ned-knapp */
            if (self->scroll_offset < max_scroll) self->scroll_offset++;
        } else {
            /* Spor-klikk */
            uint32_t track_y = my - (abs_y + 18);
            uint32_t track_h = (self->height > 36) ? (self->height - 36) : 1;
            uint32_t new_off = (track_y * max_scroll) / track_h;
            if (new_off > max_scroll) new_off = max_scroll;
            self->scroll_offset = new_off;
        }
        window_manager_needs_update = true;
        return;
    }

    /* Klikk på rad i listen */
    uint32_t rel_y = my - (abs_y + 2);
    uint32_t row_idx = rel_y / item_h;
    if (row_idx >= max_rows) return;

    uint32_t target_visible_index = self->scroll_offset + row_idx;
    TreeNode* clicked_node = component_tree_get_node_by_visible_index(self, target_visible_index);
    if (!clicked_node) return;

    bool was_already_selected = (self->selected_node == clicked_node);

    if (self->type == WIDGET_TYPE_TREE) {
        if (clicked_node->is_folder) {
            if (clicked_node->first_child == NULL) {
                /* Bygg full sti oppover og last inn undermapper on-demand */
                TreeNode* chain[32];
                int d = 0;
                TreeNode* cur = clicked_node;
                while (cur != NULL && d < 32) {
                    chain[d++] = cur;
                    cur = cur->parent;
                }
                char full_path[256];
                uint32_t pos = 0U;
                full_path[pos++] = '/';
                for (int i = d - 1; i >= 0; i--) {
                    const char* nm = chain[i]->text;
                    if (!nm || nm[0] == '\0' || (nm[0] == '/' && nm[1] == '\0')) continue;
                    if (pos > 1U && pos + 1U < sizeof(full_path)) full_path[pos++] = '/';
                    uint32_t j = 0U;
                    while (nm[j] != '\0' && pos + 1U < sizeof(full_path)) {
                        full_path[pos++] = nm[j++];
                    }
                }
                full_path[pos] = '\0';
                component_tree_populate_from_dir(self, clicked_node, full_path);
            }
            component_tree_set_expanded(self, clicked_node, !clicked_node->is_expanded);
        }
        /* Alltid velg noden i venstre tre slik at høyre panel oppdaterer mappen */
        self->selected_node = clicked_node;
        window_manager_needs_update = true;
        if (self->on_tree_select != NULL) {
            self->on_tree_select(self, clicked_node, self->user_data);
        }
        return;
    }

    if (was_already_selected && self->on_tree_activate != NULL) {
        self->on_tree_activate(self, clicked_node, self->user_data);
    } else {
        component_tree_select_node(self, clicked_node);
    }
}

/* ------------------------------------------------------------------
 *   AUTOMATISK POPULERING FRA VFS DISK-MAPPER
 * ------------------------------------------------------------------*/

typedef struct {
    Widget*   tree;
    TreeNode* parent;
} TreePopulateContext;

static void tree_populate_callback(const char* name, uint8_t attr, uint32_t size_bytes, void* ctx) {
    TreePopulateContext* pctx = (TreePopulateContext*)ctx;
    if (!pctx || !name) return;

    /* Hopp over . og .. */
    if (name[0] == '.' && (name[1] == '\0' || (name[1] == '.' && name[2] == '\0'))) {
        return;
    }

    bool is_dir = ((attr & 0x10) != 0);
    if (!is_dir && pctx->tree->type == WIDGET_TYPE_TREE) {
        return;
    }
    TreeNode* added = component_tree_add_node(pctx->tree, pctx->parent, name, is_dir, (void*)(uintptr_t)size_bytes);
    if (is_dir && added != NULL) {
        added->is_expanded = false;
    }
}

int component_tree_populate_from_dir(Widget* tree, TreeNode* parent, const char* dir_path) {
    if (!tree || !dir_path) return -1;

    TreePopulateContext ctx;
    ctx.tree   = tree;
    ctx.parent = parent;

    extern int disk_list_directory(const char* dir_path, void (*callback)(const char*, uint8_t, uint32_t, void*), void* ctx);
    return disk_list_directory(dir_path, tree_populate_callback, &ctx);
}

/* ==================================================================
 *   GENERISK RING 0 FIL-DIALOGBOKS (APNE / LAGRE / LAGRE SOM)
 * ==================================================================*/
#include "shared_api.h"
extern volatile shared_bridge_t* syscall_hent_prosess_bro(uint32_t pid);

typedef struct {
    bool     active;
    uint32_t owner_pid;
    bool     is_save;
    Window*  win;
    Window*  prev_win;
    Widget*  lbl_dir;
    Widget*  list_widget;
    Widget*  txt_name;
    char     current_dir[256];
    char     dir_label[272];
    char     result_path[256];
    uint32_t result_pid;
} KernelFileDialogState;

static KernelFileDialogState g_fd = { 0 };

static void fd_strcpy(char* dst, const char* src, uint32_t cap) {
    if (!dst || cap == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    uint32_t i = 0;
    while (src[i] != '\0' && i + 1U < cap) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static uint32_t fd_strlen(const char* s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

static void fd_set_textbox_text(Widget* tb, const char* text) {
    if (!tb) return;
    const char* src = text ? text : "";
    uint32_t len = fd_strlen(src);
    if (tb->input_tekst == NULL || len + 8U >= tb->buffer_kapasitet) {
        uint32_t cap = (len + 64U > 256U) ? (len + 64U) : 256U;
        char* nb = (char*)memory_manager_allocate(cap);
        if (!nb) return;
        if (tb->input_tekst) memory_manager_free(tb->input_tekst);
        tb->input_tekst = nb;
        tb->buffer_kapasitet = cap;
    }
    for (uint32_t i = 0; i < len; i++) tb->input_tekst[i] = src[i];
    tb->input_tekst[len] = '\0';
    tb->tekst_lengde = len;
}

static void fd_free_nodes(TreeNode* node) {
    while (node != NULL) {
        TreeNode* next = node->next_sibling;
        if (node->first_child) fd_free_nodes(node->first_child);
        if (node->text) memory_manager_free(node->text);
        if (node->user_data) memory_manager_free(node->user_data);
        memory_manager_free(node);
        node = next;
    }
}

static void fd_refresh_dir(void) {
    if (!g_fd.active || !g_fd.list_widget) return;
    if (g_fd.current_dir[0] == '\0') fd_strcpy(g_fd.current_dir, "/", sizeof(g_fd.current_dir));

    const char* pfx = "Mappe: ";
    uint32_t p = 0;
    while (pfx[p] != '\0') { g_fd.dir_label[p] = pfx[p]; p++; }
    uint32_t d = 0;
    while (g_fd.current_dir[d] != '\0' && p + 1U < sizeof(g_fd.dir_label)) {
        g_fd.dir_label[p++] = g_fd.current_dir[d++];
    }
    g_fd.dir_label[p] = '\0';
    if (g_fd.lbl_dir) g_fd.lbl_dir->tekst = g_fd.dir_label;

    if (g_fd.list_widget->tree_root) {
        fd_free_nodes(g_fd.list_widget->tree_root);
        g_fd.list_widget->tree_root = NULL;
    }
    g_fd.list_widget->selected_node = NULL;
    g_fd.list_widget->scroll_offset = 0;
    g_fd.list_widget->total_items = 0;
    component_tree_populate_from_dir(g_fd.list_widget, NULL, g_fd.current_dir);
    window_manager_needs_update = true;
}

static void fd_finish(bool accepted) {
    if (!g_fd.active) return;
    uint32_t pid = g_fd.owner_pid;
    Window* dlg_w = g_fd.win;
    Window* prev_w = g_fd.prev_win;

    if (accepted) {
        const char* fn = (g_fd.txt_name && g_fd.txt_name->input_tekst) ? g_fd.txt_name->input_tekst : "";
        while (*fn == ' ') fn++;
        if (fn[0] == '\0') return;

        char full[256];
        uint32_t pos = 0;
        if (fn[0] == '/') {
            fd_strcpy(full, fn, sizeof(full));
        } else {
            uint32_t dl = fd_strlen(g_fd.current_dir);
            for (uint32_t i = 0; i < dl && pos + 2U < sizeof(full); i++) full[pos++] = g_fd.current_dir[i];
            if (pos == 0 || full[pos - 1] != '/') full[pos++] = '/';
            uint32_t fl = fd_strlen(fn);
            for (uint32_t i = 0; i < fl && pos + 1U < sizeof(full); i++) full[pos++] = fn[i];
            full[pos] = '\0';
        }
        fd_strcpy(g_fd.result_path, full, sizeof(g_fd.result_path));
        g_fd.result_pid = pid;
    }

    if (g_fd.list_widget && g_fd.list_widget->tree_root) {
        fd_free_nodes(g_fd.list_widget->tree_root);
        g_fd.list_widget->tree_root = NULL;
        g_fd.list_widget->selected_node = NULL;
    }
    g_fd.active = false;
    g_fd.win = NULL;
    g_fd.lbl_dir = NULL;
    g_fd.list_widget = NULL;
    g_fd.txt_name = NULL;

    extern Widget* window_manager_aktiv_widget;
    extern ProgramLink* vindus_liste_hode;
    window_manager_aktiv_widget = NULL;

    if (dlg_w != NULL) {
        ProgramLink* prev_l = NULL;
        ProgramLink* cur_l = vindus_liste_hode;
        while (cur_l != NULL) {
            if (cur_l->win == dlg_w) {
                if (prev_l != NULL) prev_l->next = cur_l->next;
                else vindus_liste_hode = cur_l->next;
                memory_manager_free(cur_l);
                break;
            }
            prev_l = cur_l;
            cur_l = cur_l->next;
        }
        ChildNode* ch = dlg_w->children_head;
        while (ch != NULL) {
            ChildNode* nx = ch->next;
            if (ch->ptr != NULL) {
                Widget* cw = (Widget*)ch->ptr;
                if (cw->destroy) cw->destroy(cw);
                else {
                    if (cw->input_tekst) memory_manager_free(cw->input_tekst);
                    memory_manager_free(cw);
                }
            }
            memory_manager_free(ch);
            ch = nx;
        }
        if (dlg_w->tittel) memory_manager_free((void*)dlg_w->tittel);
        memory_manager_free(dlg_w);
    }
    if (prev_w != NULL) {
        if (prev_w->menu_bar != NULL) {
            prev_w->menu_bar->active_menu_id = 0U;
        }
        aktivt_vindu = prev_w;
    }

    volatile shared_bridge_t* pbox = syscall_hent_prosess_bro(pid);
    if (pbox != NULL) {
        pbox->io.win_event_type = accepted ? 6U : 7U;
        pbox->io.win_alloc_id   = 0U;
    }
    window_manager_needs_update = true;
}

static void fd_on_up_click(Widget* self, void* user_data) {
    (void)self; (void)user_data;
    if (!g_fd.active) return;
    uint32_t len = fd_strlen(g_fd.current_dir);
    if (len <= 1U) {
        fd_strcpy(g_fd.current_dir, "/", sizeof(g_fd.current_dir));
    } else {
        if (g_fd.current_dir[len - 1] == '/') len--;
        while (len > 0 && g_fd.current_dir[len - 1] != '/') len--;
        if (len <= 1U) {
            fd_strcpy(g_fd.current_dir, "/", sizeof(g_fd.current_dir));
        } else {
            g_fd.current_dir[len - 1] = '\0';
        }
    }
    fd_refresh_dir();
}

static void fd_on_list_select(Widget* tree, TreeNode* node, void* user_data) {
    (void)tree; (void)user_data;
    if (!g_fd.active || !node || !node->text) return;
    if (node->is_folder) {
        uint32_t dl = fd_strlen(g_fd.current_dir);
        if (dl > 1U && g_fd.current_dir[dl - 1] != '/' && dl + 1U < sizeof(g_fd.current_dir)) {
            g_fd.current_dir[dl++] = '/';
            g_fd.current_dir[dl] = '\0';
        }
        uint32_t nl = fd_strlen(node->text);
        for (uint32_t i = 0; i < nl && dl + 1U < sizeof(g_fd.current_dir); i++) {
            g_fd.current_dir[dl++] = node->text[i];
        }
        g_fd.current_dir[dl] = '\0';
        fd_refresh_dir();
    } else {
        fd_set_textbox_text(g_fd.txt_name, node->text);
        window_manager_needs_update = true;
    }
}

static void fd_on_list_activate(Widget* tree, TreeNode* node, void* user_data) {
    (void)tree; (void)user_data;
    if (!g_fd.active || !node || !node->text) return;
    if (!node->is_folder) {
        fd_set_textbox_text(g_fd.txt_name, node->text);
        fd_finish(true);
    }
}

static void fd_on_ok_click(Widget* self, void* user_data) {
    (void)self; (void)user_data;
    fd_finish(true);
}

static void fd_on_cancel_click(Widget* self, void* user_data) {
    (void)self; (void)user_data;
    fd_finish(false);
}

bool component_filedialog_handle_key(char ascii) {
    if (!g_fd.active || !g_fd.win || aktivt_vindu != g_fd.win || !g_fd.txt_name) {
        return false;
    }
    if (ascii == '\r' || ascii == '\n') {
        fd_finish(true);
        return true;
    }
    if (ascii == 27) {
        fd_finish(false);
        return true;
    }
    Widget* tb = g_fd.txt_name;
    uint32_t len = tb->tekst_lengde;
    if (ascii == '\b' || ascii == 127) {
        if (len > 0 && tb->input_tekst) {
            tb->input_tekst[len - 1] = '\0';
            tb->tekst_lengde = len - 1;
            window_manager_needs_update = true;
        }
        return true;
    }
    if ((uint8_t)ascii >= 32U && (uint8_t)ascii <= 126U && len < 60U) {
        if (tb->input_tekst == NULL || len + 4U >= tb->buffer_kapasitet) {
            char* nb = (char*)memory_manager_allocate(256U);
            if (!nb) return true;
            if (tb->input_tekst) {
                for (uint32_t i = 0; i < len; i++) nb[i] = tb->input_tekst[i];
                memory_manager_free(tb->input_tekst);
            }
            tb->input_tekst = nb;
            tb->buffer_kapasitet = 256U;
        }
        tb->input_tekst[len] = ascii;
        tb->input_tekst[len + 1] = '\0';
        tb->tekst_lengde = len + 1;
        window_manager_needs_update = true;
    }
    return true;
}

int component_filedialog_get_result_path(uint32_t owner_pid, char* out_path, uint32_t max_len) {
    if (!out_path || max_len == 0 || g_fd.result_pid != owner_pid || g_fd.result_path[0] == '\0') {
        return 0;
    }
    fd_strcpy(out_path, g_fd.result_path, max_len);
    return 1;
}

Window* component_filedialog_create(uint32_t owner_pid, const char* tittel,
                                    const char* start_dir, const char* default_filename,
                                    bool is_save) {
    if (g_fd.active && g_fd.win != NULL) {
        window_manager_lukk_vindu_ved_peker(g_fd.win);
g_fd.active = false;
}
uint32_t sw = component_get_screen_w();
uint32_t sh = component_get_screen_h();
uint32_t dlg_w = 440U;
uint32_t dlg_h = 348U;
uint32_t dlg_x = (sw > dlg_w) ? (sw - dlg_w) / 2U : 40U;
uint32_t dlg_y = (sh > dlg_h) ? (sh - dlg_h) / 2U : 30U;
Window* prev = aktivt_vindu;
const char* title = tittel ? tittel : (is_save ? "Lagre fil som" : "Apne fil");
Window* win = window_manager_create_window(dlg_x, dlg_y, dlg_w, dlg_h, 0x001E293BU, title);
if (!win) return NULL;
g_fd.active         = true;
g_fd.owner_pid      = owner_pid;
g_fd.is_save        = is_save;
g_fd.win            = win;
g_fd.prev_win       = prev;
g_fd.result_path[0] = '\0';
g_fd.result_pid     = 0;
if (start_dir && start_dir[0] == '/') {
fd_strcpy(g_fd.current_dir, start_dir, sizeof(g_fd.current_dir));
} else {
fd_strcpy(g_fd.current_dir, "/", sizeof(g_fd.current_dir));
}
g_fd.lbl_dir = component_create_label(14U, 34U, "Mappe: /", 0x0038BDF8U, true);
if (g_fd.lbl_dir) window_add_widget(win, g_fd.lbl_dir);
Widget* btn_up = component_create_button(dlg_w - 86U, 28U, 72U, 24U, "[..] Opp", 0x00334155U, fd_on_up_click);
if (btn_up) window_add_widget(win, btn_up);
g_fd.list_widget = component_create_list(14U, 58U, dlg_w - 28U, 198U, fd_on_list_select);
if (g_fd.list_widget) {
g_fd.list_widget->on_tree_select   = fd_on_list_select;
g_fd.list_widget->on_tree_activate = fd_on_list_activate;
window_add_widget(win, g_fd.list_widget);
}
Widget* lbl_fn = component_create_label(14U, 272U, "Filnavn:", 0x00E2E8F0U, true);
if (lbl_fn) window_add_widget(win, lbl_fn);
Widget* tb = (Widget*)memory_manager_allocate(sizeof(Widget));
if (tb) {
for (uint32_t i = 0; i < sizeof(Widget); i++) ((uint8_t*)tb)[i] = 0;
tb->x = 88U;
tb->y = 266U;
tb->width = dlg_w - 102U;
tb->height = 24U;
tb->bakgrunns_farge = 0x000F172AU;
tb->forgrunns_farge = 0x00F8FAFCU;
tb->type = WIDGET_TYPE_TEXTBOX;
tb->this = tb;
tb->draw = widget_draw_textbox_multiline;
tb->mouse_up = default_widget_textbox_mouse_up;
g_fd.txt_name = tb;
fd_set_textbox_text(tb, default_filename ? default_filename : "");
window_add_widget(win, tb);
}
uint32_t btn_y = dlg_h - 38U;
Widget* btn_ok = component_create_button(dlg_w - 186U, btn_y, 82U, 26U,
is_save ? "Lagre" : "Apne",
is_save ? 0x002E7D32U : 0x001565C0U,
fd_on_ok_click);
if (btn_ok) window_add_widget(win, btn_ok);
Widget* btn_can = component_create_button(dlg_w - 94U, btn_y, 80U, 26U,
"Avbryt", 0x0064748BU, fd_on_cancel_click);
if (btn_can) window_add_widget(win, btn_can);
fd_refresh_dir();
window_manager_needs_update = true;
return win;
}

void component_filedialog_notify_window_closed(Window* win_ptr) {
    if (!g_fd.active || win_ptr == NULL || g_fd.win != win_ptr) return;
    uint32_t pid = g_fd.owner_pid;
    Window* prev_w = g_fd.prev_win;
    g_fd.active = false;
    g_fd.win = NULL;
    g_fd.lbl_dir = NULL;
    g_fd.list_widget = NULL;
    g_fd.txt_name = NULL;
    if (prev_w != NULL) {
        aktivt_vindu = prev_w;
    }
    volatile shared_bridge_t* pbox = syscall_hent_prosess_bro(pid);
    if (pbox != NULL) {
        pbox->io.win_event_type = 7U;
        pbox->io.win_alloc_id   = 0U;
    }
}


static struct {
    bool     active;
    uint32_t owner_pid;
    Window*  win;
    Window*  prev_win;
    Widget*  txt_pw;
    char     raw_pw[64];
    uint32_t raw_len;
} g_pw = { false, 0U, NULL, NULL, NULL, { 0 }, 0U };

static void pw_sync_masked_text(void) {
    if (!g_pw.txt_pw) return;
    char stars[64];
    uint32_t n = (g_pw.raw_len < 63U) ? g_pw.raw_len : 63U;
    for (uint32_t i = 0U; i < n; i++) stars[i] = '*';
    stars[n] = '\0';
    fd_set_textbox_text(g_pw.txt_pw, stars);
}

static void pw_finish(uint32_t btn_res) {
    if (!g_pw.active) return;
    uint32_t pid = g_pw.owner_pid;
    Window* w = g_pw.win;
    Window* prev_w = g_pw.prev_win;

    g_fd.result_pid = pid;
    *(g_fd.result_path + 0) = '\0';
    if (btn_res == 1U) {
        fd_strcpy(g_fd.result_path, g_pw.raw_pw, sizeof(g_fd.result_path));
    }

    for (uint32_t i = 0U; i < sizeof(g_pw.raw_pw); i++) g_pw.raw_pw[i] = '\0';
    g_pw.raw_len = 0U;
    g_pw.active  = false;
    g_pw.win     = NULL;
    g_pw.txt_pw  = NULL;

    if (w != NULL) {
        window_manager_lukk_vindu_ved_peker(w);
    }
    if (prev_w != NULL) {
        aktivt_vindu = prev_w;
    }

    volatile shared_bridge_t* pbox = syscall_hent_prosess_bro(pid);
    if (pbox != NULL) {
        pbox->io.win_event_type = 8U; /* WIDGET_EVENT_MSGBOX_RESULT */
        pbox->io.win_alloc_id   = btn_res;
    }
    window_manager_needs_update = true;
}

static void pw_on_ok_click(Widget* btn, void* user_data) { (void)btn; (void)user_data; pw_finish(1U); }
static void pw_on_cancel_click(Widget* btn, void* user_data) { (void)btn; (void)user_data; pw_finish(2U); }

static void pw_textbox_key_down(Widget* self, uint32_t key_code, char ascii) {
    (void)self;
    (void)key_code;
    if (ascii == '\n' || ascii == '\r') {
        pw_finish(1U);
        return;
    }
    if (ascii == 27) {
        pw_finish(2U);
        return;
    }
    if (ascii == '\b') {
        if (g_pw.raw_len > 0U) {
            g_pw.raw_len--;
            g_pw.raw_pw[g_pw.raw_len] = '\0';
            pw_sync_masked_text();
            window_manager_needs_update = true;
        }
        return;
    }
    if (ascii >= 32 && ascii < 127 && g_pw.raw_len + 1U < sizeof(g_pw.raw_pw)) {
        g_pw.raw_pw[g_pw.raw_len++] = ascii;
        g_pw.raw_pw[g_pw.raw_len] = '\0';
        pw_sync_masked_text();
        window_manager_needs_update = true;
    }
}

struct Window* component_password_dialog_create(uint32_t owner_pid, const char* tittel, const char* melding) {
    if (g_pw.active && g_pw.win != NULL) {
        pw_finish(2U);
    }

    uint32_t sw = component_get_screen_w();
    uint32_t sh = component_get_screen_h();
    uint32_t dlg_w = 380U;
    uint32_t dlg_h = 176U;
    uint32_t dlg_x = (sw > dlg_w) ? ((sw - dlg_w) / 2U) : 40U;
    uint32_t dlg_y = (sh > dlg_h) ? ((sh - dlg_h) / 2U) : 40U;

    Window* prev_w = aktivt_vindu;
    Window* win = window_manager_create_window(dlg_x, dlg_y, dlg_w, dlg_h, 0x001E293BU,
                                               (tittel && *tittel) ? tittel : "Sudo-autentisering");
    if (!win) return NULL;

    for (uint32_t i = 0U; i < sizeof(g_pw.raw_pw); i++) g_pw.raw_pw[i] = '\0';
    g_pw.raw_len   = 0U;
    g_pw.active    = true;
    g_pw.owner_pid = owner_pid;
    g_pw.win       = win;
    g_pw.prev_win  = prev_w;
    g_pw.txt_pw    = NULL;

    Widget* lbl_msg = component_create_label(16U, 36U,
                                             (melding && *melding) ? melding : "Skriv sudo-passord for aa fortsette:",
                                             0x00F8FAFCU, true);
    if (lbl_msg) window_add_widget(win, lbl_msg);

    Widget* lbl_pw = component_create_label(16U, 72U, "Passord:", 0x0038BDF8U, true);
    if (lbl_pw) window_add_widget(win, lbl_pw);

    Widget* tb = (Widget*)memory_manager_allocate(sizeof(Widget));
    if (tb) {
        for (uint32_t i = 0; i < sizeof(Widget); i++) ((uint8_t*)tb)[i] = 0;
        tb->x = 92U;
        tb->y = 66U;
        tb->width = dlg_w - 108U;
        tb->height = 26U;
        tb->bakgrunns_farge = 0x000F172AU;
        tb->forgrunns_farge = 0x00F8FAFCU;
        tb->type = WIDGET_TYPE_TEXTBOX;
        tb->this = tb;
        tb->draw = widget_draw_textbox_multiline;
        tb->mouse_up = default_widget_textbox_mouse_up;
        tb->key_down = pw_textbox_key_down;
        g_pw.txt_pw = tb;
        fd_set_textbox_text(tb, "");
        window_add_widget(win, tb);
    }

    uint32_t btn_y = dlg_h - 40U;
    Widget* btn_ok = component_create_button(dlg_w - 192U, btn_y, 88U, 28U, "Godkjenn", 0x002E7D32U, pw_on_ok_click);
    if (btn_ok) window_add_widget(win, btn_ok);

    Widget* btn_can = component_create_button(dlg_w - 96U, btn_y, 80U, 28U, "Avbryt", 0x0064748BU, pw_on_cancel_click);
    if (btn_can) window_add_widget(win, btn_can);

    aktivt_vindu = win;
    window_manager_needs_update = true;
    return win;
}
