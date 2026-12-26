// Include/libwidget.h
#ifndef LIBWIDGET_H
#define LIBWIDGET_H

#include <stdint.h>
#include <stdbool.h>

// Hendelsestyper fra widget-motoren i Ring 0
#define WIDGET_EVENT_NONE          0
#define WIDGET_EVENT_BUTTON_CLICK  1
#define WIDGET_EVENT_TREE_SELECT   2
#define WIDGET_EVENT_TREE_ACTIVATE 3
#define WIDGET_EVENT_MENU_CLICK    4
#define WIDGET_EVENT_TOOLBAR_CLICK 5
#define WIDGET_EVENT_FILEDIALOG_OK 6
#define WIDGET_EVENT_FILEDIALOG_CANCEL 7
#define WIDGET_EVENT_MSGBOX_RESULT     8
#define WIDGET_MB_YESNOCANCEL          4
#define WIDGET_ID_OK                   1
#define WIDGET_ID_CANCEL               2
#define WIDGET_ID_YES                  3
#define WIDGET_ID_NO                   4

// Komponent-opprettelse i aktivt vindu
uint32_t widget_user_add_button(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tekst);
uint32_t widget_user_add_checkbox(uint32_t x, uint32_t y, const char* label, bool checked);
uint32_t widget_user_add_label(uint32_t x, uint32_t y, const char* text, uint32_t farge);
uint32_t widget_user_add_progressbar(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t val, uint32_t max_val, uint32_t fyll_farge);
void     widget_user_set_progressbar(uint32_t widget_id, uint32_t new_val);

// Meldingsboks (modal)
void widget_user_messagebox(const char* tittel, const char* melding, uint32_t mb_type, uint32_t buttons);
void widget_user_dialog_custom(const char* tittel, const char* melding, uint32_t mb_type,
                               const char* btn1_label, uint32_t btn1_color,
                               const char* btn2_label, uint32_t btn2_color,
                               const char* btn3_label, uint32_t btn3_color);

// Hente hendelse / klikk fra brukerland
uint32_t widget_user_get_clicked_id(void);
uint32_t widget_user_poll_event(uint32_t* out_widget_id);

// Generelle tekstboks-operasjoner for alle brukerprogrammer
void widget_user_add_textbox(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const char* start_tekst);
void widget_textbox_put_char(char c);
void widget_textbox_print(const char* text);
void widget_textbox_clear(void);

// Opprett TreeView / List og faa tilbake widget_id
uint32_t widget_user_add_tree(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t bg_farge);
uint32_t widget_user_add_list(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t bg_farge);

// Populer treet automatisk fra en VFS-mappe
int widget_user_tree_populate(uint32_t widget_id, const char* path);

// Hent valgt sti og om det er en mappe (1=mappe, 0=fil, -1=ingen)
int widget_user_tree_get_selected(uint32_t widget_id, char* out_path, uint32_t max_len);

// Dynamisk vindusskalering og widget-posisjonering
void widget_user_get_window_size(uint32_t* out_w, uint32_t* out_h);
void widget_user_set_text(uint32_t widget_id, const char* tekst);
void widget_user_set_bounds(uint32_t widget_id, uint32_t x, uint32_t y, uint32_t w, uint32_t h);

// UNIVERSELLE VINDU-BARER (Menylinje, Verktoylinje, Statuslinje)
int      widget_user_attach_menubar(uint32_t bg_color, uint32_t fg_color);
uint32_t widget_user_menubar_add_menu(const char* title);
uint32_t widget_user_menubar_add_item(uint32_t menu_id, const char* label);

int      widget_user_attach_toolbar(uint32_t bg_color);
uint32_t widget_user_toolbar_add_button(const char* label, uint32_t bg_color, uint32_t fg_color);

int      widget_user_attach_statusbar(uint32_t bg_color, uint32_t fg_color);
void     widget_user_statusbar_set_text(const char* left_text, const char* right_text);
void     widget_user_get_client_bounds(uint32_t* out_top, uint32_t* out_bottom);

int widget_user_show_filedialog(const char* tittel, const char* start_dir, const char* default_filename, bool is_save);
int widget_user_filedialog_get_path(char* out_path, uint32_t max_len);

void widget_user_password_dialog(const char* tittel, const char* melding);

void widget_user_set_cursor(uint32_t cursor_type);
void widget_user_set_custom_cursor(uint32_t w, uint32_t h, const uint32_t* argb_pixels);
#endif
