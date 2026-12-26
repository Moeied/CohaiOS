/* =======================================================================
 * COHAI-OS COMPONENT ENGINE INTERFACE
 * Fil: Include/component.h
 * DESCRIPTION: Kontrakt for modulære GUI-komponenter i kjernen (Knapper,
 *              Avkrysningsbokser, Radioknapper, Etiketter, Fremdriftslinjer,
 *              Meldingsbokser og Dialogbokser).
 * ======================================================================= */
#ifndef COMPONENT_H
#define COMPONENT_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "widget.h"
#include "window.h"

/* Tilstander for komponenter */
typedef enum {
    COMPONENT_STATE_NORMAL   = 0,
    COMPONENT_STATE_HOVER    = 1,
    COMPONENT_STATE_PRESSED  = 2,
    COMPONENT_STATE_DISABLED = 3
} ComponentState;

/* Standard knapp-oppsett for MessageBox og Dialog */
#define MB_OK           1
#define MB_OKCANCEL     2
#define MB_YESNO        3
#define MB_YESNOCANCEL  4

/* Varsel-/ikontyper for MessageBox */
#define MB_TYPE_INFO    1
#define MB_TYPE_WARNING 2
#define MB_TYPE_ERROR   3

/* Retur-IDer for knapper i dialoger og meldingsbokser */
#define ID_OK           1
#define ID_CANCEL       2
#define ID_YES          3
#define ID_NO           4

/* Callback-prototyper */
typedef void (*MessageBoxCallback)(uint32_t result, void* user_data);
typedef void (*DialogCallback)(uint32_t result, struct Window* dlg, void* user_data);

#ifdef __cplusplus
extern "C" {
struct Window* component_password_dialog_create(uint32_t owner_pid, const char* tittel, const char* melding);
#endif

/* ------------------------------------------------------------------
 *   1. WIDGET / KOMPONENT FABRIKK-FUNKSJONER
 * ------------------------------------------------------------------*/

/**
 * @brief Oppretter en interaktiv trykknapp.
 * @param x Relativ X-posisjon i vinduet.
 * @param y Relativ Y-posisjon i vinduet.
 * @param w Bredde i piksler.
 * @param h Høyde i piksler.
 * @param tekst Knappens titteltekst.
 * @param bakgrunn_farge Knappens grunnfarge (0 = standard blå).
 * @param on_click Funksjon som kalles når knappen trykkes og slippes.
 */
Widget* component_create_button(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                const char* tekst, uint32_t bakgrunn_farge,
                                WidgetActionCallback on_click);

/**
 * @brief Oppretter en avkrysningsboks (CheckBox) med 14x14 boks og tekstetikett.
 */
Widget* component_create_checkbox(uint32_t x, uint32_t y, const char* label,
                                  bool checked, WidgetChangeCallback on_change);

/**
 * @brief Oppretter en radioknapp (RadioButton) tilknyttet en gruppe.
 */
Widget* component_create_radio(uint32_t x, uint32_t y, const char* label,
                               uint32_t group_id, bool checked,
                               WidgetChangeCallback on_change);

/**
 * @brief Oppretter en tekstetikett (Label) med valgfri bakgrunnsfarge eller transparent bakgrunn.
 */
Widget* component_create_label(uint32_t x, uint32_t y, const char* text,
                               uint32_t tekst_farge, bool transparent);

/**
 * @brief Oppretter en fremdriftslinje (ProgressBar) med fyllindikator og prosent.
 */
Widget* component_create_progressbar(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                     uint32_t init_val, uint32_t max_val,
                                     uint32_t fyll_farge);

/* ------------------------------------------------------------------
 *   2. INTEGRASJON MOT VINDU-SYSTEMET
 * ------------------------------------------------------------------*/

/**
 * @brief Legger en widget til som barn i et vindu.
 */
bool window_add_widget(struct Window* win, Widget* w);

/**
 * @brief Fjerner en widget fra et vindu (uten å deallokere selve widgeten).
 */
bool window_remove_widget(struct Window* win, Widget* w);

/* ------------------------------------------------------------------
 *   3. KOMPONENT-EGENSKAPER OG STYRING
 * ------------------------------------------------------------------*/
void component_set_text(Widget* w, const char* text);
void component_set_enabled(Widget* w, bool enabled);
void component_set_checked(Widget* w, bool checked);
void component_set_progress(Widget* w, uint32_t value);
void component_radio_group_select(struct Window* win, uint32_t group_id, Widget* selected_radio);

/* ------------------------------------------------------------------
 *   4. STANDARD METODER FOR TEGNING OG INTERAKSJON
 * ------------------------------------------------------------------*/
void component_button_draw(Widget* self, uint32_t parent_x, uint32_t parent_y);
void component_button_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);
void component_button_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);

void component_checkbox_draw(Widget* self, uint32_t parent_x, uint32_t parent_y);
void component_checkbox_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);
void component_checkbox_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);

void component_radio_draw(Widget* self, uint32_t parent_x, uint32_t parent_y);
void component_radio_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);
void component_radio_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);

void component_label_draw(Widget* self, uint32_t parent_x, uint32_t parent_y);

void component_progressbar_draw(Widget* self, uint32_t parent_x, uint32_t parent_y);

void component_destroy(Widget* self);

/* ------------------------------------------------------------------
 *   5. MELDINGSBOKSER OG DIALOGER
 * ------------------------------------------------------------------*/

/**
 * @brief Oppretter et modalt meldingsvindu med tittel, meldingstekst og standardknapper.
 */
struct Window* component_messagebox_create(const char* tittel, const char* melding,
                                          uint32_t mb_type, uint32_t buttons,
                                          MessageBoxCallback on_result, void* user_data);

struct Window* component_messagebox_custom_create(const char* tittel, const char* melding,
                                                 uint32_t mb_type,
                                                 const char* btn1_label, uint32_t btn1_color,
                                                 const char* btn2_label, uint32_t btn2_color,
                                                 const char* btn3_label, uint32_t btn3_color,
                                                 MessageBoxCallback on_result, void* user_data);

/**
 * @brief Oppretter en sentrert modal dialogboks for tilpasset innhold med OK/Avbryt-knapper.
 */
struct Window* component_dialog_create(const char* tittel, uint32_t w, uint32_t h,
                                       uint32_t buttons, DialogCallback on_result,
                                       void* user_data);

struct Window* component_filedialog_create(uint32_t owner_pid, const char* tittel,
                                           const char* start_dir, const char* default_filename,
                                           bool is_save);
bool component_filedialog_handle_key(char ascii);
int  component_filedialog_get_result_path(uint32_t owner_pid, char* out_path, uint32_t max_len);

/* ------------------------------------------------------------------
 *   6. LIST- OG TREEVIEW-KOMPONENTER (FLINT OG MAPPESTRUKTURER)
 * ------------------------------------------------------------------*/

/**
 * @brief Oppretter en List-komponent (flat liste med elementer).
 */
Widget* component_create_list(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                              TreeNodeSelectCallback on_select);

/**
 * @brief Oppretter en TreeView / List Tree-komponent med hierarki og foldere.
 */
Widget* component_create_tree(uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                              TreeNodeSelectCallback on_select);

/**
 * @brief Legger til et flatt element i en liste (eller rot-node i et tre).
 */
TreeNode* component_list_add_item(Widget* list, const char* text, void* user_data);

/**
 * @brief Legger til en node i et tre (under en gitt forelder, eller rot hvis parent er NULL).
 */
TreeNode* component_tree_add_node(Widget* tree, TreeNode* parent, const char* text,
                                  bool is_folder, void* user_data);

/**
 * @brief Tømmer og frigjør alle noder i treet/listen.
 */
void component_tree_clear(Widget* tree);

/**
 * @brief Fjerner en spesifikk node og dens undernoder fra treet.
 */
void component_tree_remove_node(Widget* tree, TreeNode* node);

/**
 * @brief Ekspanderer eller lukker en folder-node.
 */
void component_tree_set_expanded(Widget* tree, TreeNode* node, bool expanded);

/**
 * @brief Velger en spesifikk node programmatisk.
 */
void component_tree_select_node(Widget* tree, TreeNode* node);

/**
 * @brief Henter valgt node i treet.
 */
TreeNode* component_tree_get_selected(Widget* tree);

/**
 * @brief Hjelpefunksjon for å hente tekst fra en node.
 */
const char* component_tree_node_get_text(TreeNode* node);

/**
 * @brief Hjelpefunksjon for å hente brukerdata fra en node.
 */
void* component_tree_node_get_data(TreeNode* node);

/**
 * @brief Fyller et tre rekursivt eller flatt fra en diskmappe via VFS.
 */
int component_tree_populate_from_dir(Widget* tree, TreeNode* parent, const char* dir_path);

/* Standard tegning og mus-metoder for Tree/List */
void component_tree_draw(Widget* self, uint32_t parent_x, uint32_t parent_y);
void component_tree_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);
void component_tree_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y);

#ifdef __cplusplus
}
#endif

#endif /* COMPONENT_H */
struct Window* component_password_dialog_create(uint32_t owner_pid, const char* tittel, const char* melding);
