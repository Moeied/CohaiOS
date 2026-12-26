/* =======================================================================
 * FILE: Programs/flint/flint.c
 * DESCRIPTION: "Flint" - CohaiOS Userland File Explorer & Media Player
 *              Med utvidbar menylinje ("Fil", "Rediger", "Om"), sikker
 *              fil-sletting (sudo-sjekk + samtykke) og scrollhjul.
 * ======================================================================= */

#include "libwidget.h"
#include "libgfx.h"
#include "libio.h"
#include "user_fs.h"
#include "user_media.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void  window_user_create(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel);
extern char  io_get_char(void);
extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

#define MAX_PATH_LEN   128

#define FLINT_WIN_X    80U
#define FLINT_WIN_Y    60U
#define FLINT_WIN_W    640U
#define FLINT_WIN_H    410U

static char     current_list_path[MAX_PATH_LEN];
static char     selected_file_path[MAX_PATH_LEN];
static int      selected_item_kind = -1;
static uint32_t tree_widget_id  = 0;
static uint32_t list_widget_id  = 0;
static uint32_t btn_up_id       = 0;
static uint32_t btn_refresh_id  = 0;
static uint32_t btn_delete_id   = 0;
static uint32_t btn_stop_id     = 0;

/* Utvidbare meny-IDer for Flint */
static uint32_t menu_fil_id           = 0;
static uint32_t menu_rediger_id       = 0;
static uint32_t menu_om_id            = 0;

static uint32_t mi_fil_oppdater       = 0;
static uint32_t mi_fil_opp            = 0;
static uint32_t mi_fil_lukk           = 0;
static uint32_t mi_red_slett          = 0;
static uint32_t mi_red_stopp_media    = 0;
static uint32_t mi_om_flint           = 0;

static uint32_t cur_win_w       = FLINT_WIN_W;
static uint32_t cur_win_h       = FLINT_WIN_H;

/* Tilstand for sikker sletting og sudo-passord */
static bool     pending_delete_confirm = false;
static bool     pending_sudo_prompt    = false;
static char     pending_delete_path[MAX_PATH_LEN];
static char     sudo_pw_buf[63 + 1];
static uint32_t sudo_pw_len            = 0;

static bool          audio_playing       = false;
static int           active_video_handle = -1;
static umedia_info_t active_video_info;
static uint32_t*     video_frame_buf     = NULL;
static uint32_t      video_max_pixels    = 0;

static void sys_exit_process(int code) {
    asm volatile ("int $0x80" : : "a"(10ULL), "b"((uint64_t)(int64_t)code) : "memory");
    while (1) { asm volatile ("hlt"); }
}

static bool sys_is_root(void) {
    uint64_t ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(51ULL) : "memory");
    return (ret != 0);
}

static bool sys_sudo_elevate(const char* pw) {
    uint64_t ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(52ULL), "b"((uint64_t)(uintptr_t)pw) : "memory");
    return (ret != 0);
}

static bool is_system_protected_path(const char* path) {
    if (!path) return true;
    char up[MAX_PATH_LEN];
    uint32_t i = 0;
    while (path[i] != '\0' && i + 1U < MAX_PATH_LEN) {
        char c = path[i];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        up[i] = c;
        i++;
    }
    up[i] = '\0';

    const char* prefixes[7 + 1] = {
        "/LIBSYS", "/CONFIG", "/PROGRAMS", "/INCLUDE",
        "/LIB", "/ICONS", "/BOOT", "/SYSTEM"
    };
    for (uint32_t p = 0; p < 8U; p++) {
        const char* pfx = prefixes[p];
        uint32_t j = 0;
        bool match = true;
        while (pfx[j] != '\0') {
            if (up[j] != pfx[j]) { match = false; break; }
            j++;
        }
        if (match && (up[j] == '\0' || up[j] == '/')) return true;
    }
    return false;
}

static void uint_to_str(uint32_t val, char* buf) {
    if (val == 0) {
        *(buf + 0) = '0';
        *(buf + 1) = '\0';
        return;
    }
    char tmp[15 + 1];
    int idx = 0;
    while (val > 0 && idx < 15) {
        tmp[idx++] = (char)('0' + (val % 10U));
        val /= 10U;
    }
    int out = 0;
    while (idx > 0) {
        buf[out++] = tmp[--idx];
    }
    buf[out] = '\0';
}

static void str_copy(char* dst, const char* src, uint32_t max_len) {
    if (!dst || !src || max_len == 0) return;
    uint32_t i = 0;
    while (src[i] != '\0' && i + 1 < max_len) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void str_append(char* dst, const char* src, uint32_t max_len) {
    if (!dst || !src || max_len == 0) return;
    uint32_t dlen = 0;
    while (dst[dlen] != '\0' && dlen < max_len) dlen++;
    uint32_t i = 0;
    while (src[i] != '\0' && dlen + 1U < max_len) {
        dst[dlen++] = src[i++];
    }
    dst[dlen] = '\0';
}

static bool ends_with_ci(const char* str, const char* suffix) {
    int slen = 0;
    int suflen = 0;
    while (str[slen] != '\0') slen++;
    while (suffix[suflen] != '\0') suflen++;
    if (slen < suflen) return false;

    for (int i = 0; i < suflen; i++) {
        char a = str[slen - suflen + i];
        char b = suffix[i];
        if (a >= 'a' && a <= 'z') a = (char)(a - 'a' + 'A');
        if (b >= 'a' && b <= 'z') b = (char)(b - 'a' + 'A');
        if (a != b) return false;
    }
    return true;
}

static void navigate_up_list(void) {
    int len = 0;
    while (current_list_path[len] != '\0') len++;

    if (len <= 1) {
        *(current_list_path + 0) = '/';
        *(current_list_path + 1) = '\0';
        return;
    }
    if (current_list_path[len - 1] == '/') len--;
    while (len > 1 && current_list_path[len - 1] != '/') len--;

    if (len <= 1) {
        *(current_list_path + 0) = '/';
        *(current_list_path + 1) = '\0';
    } else {
        current_list_path[len - 1] = '\0';
    }
}

static uint32_t flint_get_toolbar_y(void) {
    uint32_t top = 28U, bottom = 0U;
    widget_user_get_client_bounds(&top, &bottom);
    if (top < 28U) top = 28U;
    return top + 4U;
}

static void flint_apply_layout(uint32_t win_w, uint32_t win_h) {
    if (win_w < 360U) win_w = 360U;
    if (win_h < 250U) win_h = 250U;

    cur_win_w = win_w;
    cur_win_h = win_h;

    uint32_t tb_y        = flint_get_toolbar_y();
    uint32_t panel_top_y = tb_y + 32U;

    widget_user_set_bounds(btn_up_id,      10U,  tb_y, 64U,  26U);
    widget_user_set_bounds(btn_refresh_id, 80U,  tb_y, 84U,  26U);
    widget_user_set_bounds(btn_delete_id,  170U, tb_y, 74U,  26U);
    widget_user_set_bounds(btn_stop_id,    250U, tb_y, 100U, 26U);

    uint32_t avail_h   = (win_h > panel_top_y + 10U) ? (win_h - panel_top_y - 10U) : 140U;
    uint32_t tree_w    = (win_w * 34U) / 100U;
    if (tree_w < 170U) tree_w = 170U;
    if (tree_w > 320U) tree_w = 320U;

    uint32_t right_x   = 10U + tree_w + 8U;
    uint32_t right_w   = (win_w > right_x + 10U) ? (win_w - right_x - 10U) : 160U;
    uint32_t list_h    = (avail_h * 56U) / 100U;
    uint32_t preview_y = panel_top_y + list_h + 6U;
    uint32_t preview_h = (avail_h > list_h + 6U) ? (avail_h - list_h - 6U) : 80U;

    widget_user_set_bounds(tree_widget_id, 10U, panel_top_y, tree_w, avail_h);
    widget_user_set_bounds(list_widget_id, right_x, panel_top_y, right_w, list_h);
    widget_user_set_bounds(0U, right_x, preview_y, right_w, preview_h);
    io_refresh_screen();
}

static void flint_stop_active_video(void) {
    window_user_blit_canvas(0U, 0U, 0U, 0U, NULL);
    io_refresh_screen();
    if (active_video_handle >= 0) {
        umedia_close(active_video_handle);
        active_video_handle = -1;
    }
    if (video_frame_buf != NULL) {
        free(video_frame_buf);
        video_frame_buf = NULL;
    }
    video_max_pixels = 0;
}

static void flint_show_status(void) {
    widget_textbox_clear();
    widget_textbox_print("Aktiv mappe: ");
    widget_textbox_print(current_list_path);
    widget_textbox_print("\n------------------------------------------\n");
    widget_textbox_print("Meny: Fil | Rediger | Om\n");
    widget_textbox_print("Dobbeltklikk: Aapne | Slett/X: Slett fil\n");
    if (sys_is_root()) {
widget_textbox_print("Rettigheter: [ROOT / SUDO AKTIV]\n");
} else {
widget_textbox_print("Rettigheter: Standard bruker (systemfiler krever sudo)\n");
}
if (audio_playing) {
widget_textbox_print("[LYD SPILLER] Klikk 'Stopp Media' eller S.\n");
}
io_refresh_screen();
}
static void flint_open_folder_in_list(const char* folder_path) {
if (!folder_path || *(folder_path + 0) == '\0') folder_path = "/";
str_copy(current_list_path, folder_path, MAX_PATH_LEN);
*(selected_file_path + 0) = '\0';
    selected_item_kind = -1;
    if (list_widget_id != 0) {
        widget_user_tree_populate(list_widget_id, current_list_path);
    }
flint_show_status();
}
static void flint_resolve_list_item_path(const char* raw_item_path, char* out_full) {
const char* name = raw_item_path;
while (*name == '/') name++;
if (*(current_list_path + 0) == '/' && *(current_list_path + 1) == '\0') {
*(out_full + 0) = '/';
str_copy(out_full + 1, name, MAX_PATH_LEN - 1);
} else {
str_copy(out_full, current_list_path, MAX_PATH_LEN);
int len = 0;
while (out_full[len] != '\0') len++;
if (len > 0 && out_full[len - 1] != '/' && len + 1 < MAX_PATH_LEN) {
out_full[len++] = '/';
out_full[len] = '\0';
}
str_copy(out_full + len, name, MAX_PATH_LEN - ((uint64_t)(uintptr_t)len));
}
}
/* Starter sikker sletteflyt med obligatorisk samtykke + sudo-sjekk */
static void flint_request_delete_selected(void) {
    char raw_path[MAX_PATH_LEN];
    char full_path[MAX_PATH_LEN];
    int kind = widget_user_tree_get_selected(list_widget_id, raw_path, MAX_PATH_LEN);
    if (kind >= 0) {
                flint_resolve_list_item_path(raw_path, full_path);
                selected_item_kind = kind;
                str_copy(selected_file_path, full_path, MAX_PATH_LEN);
    } else if (selected_item_kind >= 0 && *(selected_file_path + 0) != '\0') {
        kind = selected_item_kind;
        str_copy(full_path, selected_file_path, MAX_PATH_LEN);
    } else {
        widget_user_dialog_custom("Ingen fil valgt",
                                  "Velg en fil i listen til hoyre for aa slette.",
                                  1, "OK", 0x001565C0, NULL, 0, NULL, 0);
        return;
    }
    if (kind == 1) {
        widget_user_dialog_custom("Kan ikke slette mappe",
                                  "Kun enkeltfiler kan slettes fra Flint.",
                                  2, "OK", 0x001565C0, NULL, 0, NULL, 0);
        return;
    }
str_copy(pending_delete_path, full_path, MAX_PATH_LEN);
pending_delete_confirm = true;
pending_sudo_prompt    = false;
char msg[255 + 1];
*(msg + 0) = '\0';
if (is_system_protected_path(full_path)) {
str_append(msg, "ADVARSEL: SYSTEMFIL! Krever sudo.\nVil du virkelig slette:\n", sizeof(msg));
} else {
str_append(msg, "ADVARSEL: Filen slettes permanent!\nBekreft sletting av:\n", sizeof(msg));
}
str_append(msg, full_path, sizeof(msg));
widget_user_dialog_custom("Bekreft sletting", msg, 2,
"Slett",  0x00C62828,
"Avbryt", 0x0064748B,
NULL,     0);
}
static void flint_execute_delete(void) {
if (ufs_delete_file(pending_delete_path)) {
widget_user_tree_populate(tree_widget_id, "/");
flint_open_folder_in_list(current_list_path);
widget_textbox_clear();
widget_textbox_print("SLETTET: ");
widget_textbox_print(pending_delete_path);
widget_textbox_print("\n");
io_refresh_screen();
widget_user_dialog_custom("Fil slettet", pending_delete_path, 0,
"OK", 0x002E7D32, NULL, 0, NULL, 0);
} else {
widget_user_dialog_custom("Sletting feilet",
"Tilgang nektet eller filen er skrivebeskyttet.",
2, "OK", 0x00C62828, NULL, 0, NULL, 0);
}
pending_delete_confirm = false;
pending_sudo_prompt    = false;
*(pending_delete_path + 0) = '\0';
}
/* Bygger opp den utvidbare menylinjen ("Fil", "Rediger", "Om") */
static void flint_init_menubar(void) {
widget_user_attach_menubar(0x00252A34, 0x00ECEFF4);
menu_fil_id     = widget_user_menubar_add_menu("Fil");
menu_rediger_id = widget_user_menubar_add_menu("Rediger");
menu_om_id      = widget_user_menubar_add_menu("Om");
/* Fil-meny */
mi_fil_oppdater = widget_user_menubar_add_item(menu_fil_id, "Oppdater");
mi_fil_opp      = widget_user_menubar_add_item(menu_fil_id, "Gaa opp");
mi_fil_lukk     = widget_user_menubar_add_item(menu_fil_id, "Lukk");
/* Rediger-meny */
mi_red_slett       = widget_user_menubar_add_item(menu_rediger_id, "Slett valgt fil");
mi_red_stopp_media = widget_user_menubar_add_item(menu_rediger_id, "Stopp media");
/* Om-meny */
mi_om_flint = widget_user_menubar_add_item(menu_om_id, "Om Flint");
}
static void flint_handle_menu_action(uint32_t item_id) {
pending_sudo_prompt = false;
if (item_id == mi_fil_oppdater) {
flint_stop_active_video();
widget_user_tree_populate(tree_widget_id, "/");
flint_open_folder_in_list(current_list_path);
} else if (item_id == mi_fil_opp) {
flint_stop_active_video();
navigate_up_list();
flint_open_folder_in_list(current_list_path);
} else if (item_id == mi_fil_lukk) {
flint_stop_active_video();
if (audio_playing) umedia_stop_audio();
sys_exit_process(0);
} else if (item_id == mi_red_slett) {
flint_stop_active_video();
flint_request_delete_selected();
} else if (item_id == mi_red_stopp_media) {
flint_stop_active_video();
if (audio_playing) {
umedia_stop_audio();
audio_playing = false;
}
flint_show_status();
} else if (item_id == mi_om_flint) {
widget_user_dialog_custom("Om Flint Filutforsker",
"Flint Filutforsker & Mediespiller\nCohaiOS 64-bit Ring 3\nStotter VFS, medier og sikker sletting.",
0, "Lukk", 0x001565C0, NULL, 0, NULL, 0);
}
}
static void flint_draw_video_frame(void) {
if (active_video_handle < 0 || video_frame_buf == NULL) return;
int res = umedia_read_next_frame(active_video_handle, video_frame_buf, video_max_pixels);
if (res == 1) {
uint32_t panel_top_y = flint_get_toolbar_y() + 32U;
uint32_t tree_w = (cur_win_w * 34U) / 100U;
if (tree_w < 170U) tree_w = 170U;
if (tree_w > 320U) tree_w = 320U;
uint32_t right_x = 10U + tree_w + 8U;
uint32_t avail_h = cur_win_h - panel_top_y - 10U;
uint32_t list_h  = (avail_h * 56U) / 100U;
uint32_t w = active_video_info.width;
uint32_t h = active_video_info.height;
uint32_t rel_x = right_x + 10U;
uint32_t rel_y = panel_top_y + list_h + 34U;
window_user_blit_canvas(rel_x, rel_y, w, h, video_frame_buf);
io_refresh_screen();

uint32_t fps = (active_video_info.fps > 0U && active_video_info.fps <= 60U) ? active_video_info.fps : 15U;
uint64_t wait_cycles = (1000000ULL / (uint64_t)fps);
uint32_t lo1, hi1, lo2, hi2;
asm volatile("rdtsc" : "=a"(lo1), "=d"(hi1));
uint64_t start_tsc = ((uint64_t)hi1 << 32) | lo1;
while (1) {
asm volatile("rdtsc" : "=a"(lo2), "=d"(hi2));
uint64_t now_tsc = ((uint64_t)hi2 << 32) | lo2;
if (now_tsc - start_tsc >= wait_cycles) break;
asm volatile("pause");
}
} else {
flint_stop_active_video();
flint_show_status();
widget_textbox_print("[VIDEO FERDIG]\n");
io_refresh_screen();
}
}
static void flint_open_file(const char* full_path) {
if (!full_path) return;
flint_stop_active_video();
if (ends_with_ci(full_path, ".WAV") || ends_with_ci(full_path, ".MP3")) {
flint_stop_active_video();
umedia_stop_audio();
widget_textbox_clear();
widget_textbox_print("Spiller lyd: ");
widget_textbox_print(full_path);
widget_textbox_print("\n");
if (umedia_play_audio(full_path)) {
audio_playing = true;
widget_textbox_print("Status: Spiller av... (Trykk S for stopp)\n");
} else {
audio_playing = false;
widget_textbox_print("Status: Kunne ikke spille av lydfilen.\n");
}
io_refresh_screen();
return;
}
if (ends_with_ci(full_path, ".AVI") ||
ends_with_ci(full_path, ".MPG") ||
ends_with_ci(full_path, ".MPEG") ||
ends_with_ci(full_path, ".MP4")) {
flint_stop_active_video();
umedia_info_t info;
uint8_t* z = (uint8_t*)&info;
for (uint32_t i = 0; i < sizeof(umedia_info_t); i++) z[i] = 0;
int handle = umedia_open(full_path, &info);
if (handle < 0) {
widget_textbox_clear();
widget_textbox_print("Kunne ikke aapne video: ");
widget_textbox_print(full_path);
io_refresh_screen();
return;
}
char w_buf[15 + 1], h_buf[15 + 1];
uint_to_str(info.width, w_buf);
uint_to_str(info.height, h_buf);
widget_textbox_clear();
widget_textbox_print("Video (");
widget_textbox_print(info.format_name);
widget_textbox_print("): ");
widget_textbox_print(full_path);
widget_textbox_print(" [");
widget_textbox_print(w_buf);
widget_textbox_print("x");
widget_textbox_print(h_buf);
widget_textbox_print("]\n");
io_refresh_screen();
uint32_t pixels = info.width * info.height;
if (pixels > 0 && pixels <= (640U * 480U)) {
video_frame_buf = (uint32_t*)malloc(pixels * 4U);
if (video_frame_buf != NULL) {
active_video_handle = handle;
active_video_info   = info;
video_max_pixels    = pixels;
flint_draw_video_frame();
return;
}
}
umedia_close(handle);
return;
}
if (ends_with_ci(full_path, ".CFG") || ends_with_ci(full_path, ".TXT") ||
ends_with_ci(full_path, ".C")   || ends_with_ci(full_path, ".H")   ||
ends_with_ci(full_path, ".ASM")) {
flint_stop_active_video();
uint8_t* preview = (uint8_t*)malloc(512);
if (preview != NULL) {
int32_t read_bytes = ufs_read_file(full_path, preview, 511);
widget_textbox_clear();
widget_textbox_print("Forhaandsvisning: ");
widget_textbox_print(full_path);
widget_textbox_print("\n------------------------------------------\n");
if (read_bytes > 0) {
preview[read_bytes] = '\0';
widget_textbox_print((const char*)preview);
} else {
widget_textbox_print("(Tom fil eller lesefeil)\n");
}
free(preview);
io_refresh_screen();
}
return;
}
flint_stop_active_video();
widget_textbox_clear();
widget_textbox_print("Fil: ");
widget_textbox_print(full_path);
int32_t sz = ufs_file_size(full_path);
if (sz >= 0) {
char sz_buf[15 + 1];
uint_to_str(((uint64_t)(uintptr_t)sz), sz_buf);
widget_textbox_print("\nStorrelse: ~");
widget_textbox_print(sz_buf);
widget_textbox_print(" bytes\n");
}
io_refresh_screen();
}
void main(void) {
*(current_list_path + 0) = '/';
*(current_list_path + 1) = '\0';
window_user_create(FLINT_WIN_X, FLINT_WIN_Y, FLINT_WIN_W, FLINT_WIN_H, 0x00181A1F, "Flint Filutforsker");
/* Utvidbar menylinje ("Fil", "Rediger", "Om") */
flint_init_menubar();
uint32_t tb_y        = flint_get_toolbar_y();
uint32_t panel_top_y = tb_y + 32U;
/* Verktøylinje */
btn_up_id      = widget_user_add_button(10,  tb_y, 64,  26, 0x002E3440, "Opp");
btn_refresh_id = widget_user_add_button(80,  tb_y, 84,  26, 0x002E3440, "Oppdater");
btn_delete_id  = widget_user_add_button(170, tb_y, 74,  26, 0x00A83232, "Slett");
btn_stop_id    = widget_user_add_button(250, tb_y, 100, 26, 0x004C566A, "Stopp Media");
/* Venstre panel: Hoved-mappetre (TreeView) */
tree_widget_id = widget_user_add_tree(10, panel_top_y, 210, 300, 0x001E222A);
/* Høyre toppanel: Mappeinnhold (ListView) */
list_widget_id = widget_user_add_list(228, panel_top_y, 402, 168, 0x001B1F27);
/* Høyre bunnpanel: Forhåndsvisning / Mediespiller */
widget_user_add_textbox(228, panel_top_y + 174, 402, 126, "");
widget_user_tree_populate(tree_widget_id, "/");
flint_open_folder_in_list("/");
flint_apply_layout(FLINT_WIN_W, FLINT_WIN_H);
while (1) {
io_update_input();
int32_t wheel = io_get_mouse_wheel();
if (wheel > 0 && !pending_sudo_prompt) {
flint_stop_active_video();
navigate_up_list();
flint_open_folder_in_list(current_list_path);
}
uint32_t win_w = 0, win_h = 0;
widget_user_get_window_size(&win_w, &win_h);
if (win_w > 0 && win_h > 0 && (win_w != cur_win_w || win_h != cur_win_h)) {
flint_apply_layout(win_w, win_h);
}
uint32_t ev_widget_id = 0;
uint32_t ev_type = widget_user_poll_event(&ev_widget_id);
if (ev_type == WIDGET_EVENT_MENU_CLICK) {
flint_handle_menu_action(ev_widget_id);
} else if (ev_type == WIDGET_EVENT_MSGBOX_RESULT && pending_sudo_prompt) {
pending_sudo_prompt = false;
if (ev_widget_id == 1U) {
char pw_in[64];
*pw_in = '\0';
widget_user_filedialog_get_path(pw_in, sizeof(pw_in));
if (sys_sudo_elevate(pw_in)) {
flint_execute_delete();
} else {
*(pending_delete_path + 0) = '\0';
widget_user_dialog_custom("Autentisering feilet",
"Feil sudo-passord! Systemfilen ble ikke slettet.",
2, "OK", 0x00C62828, NULL, 0, NULL, 0);
}
} else {
*(pending_delete_path + 0) = '\0';
flint_show_status();
}
} else if (ev_type == WIDGET_EVENT_MSGBOX_RESULT && pending_delete_confirm) {
pending_delete_confirm = false;
if (ev_widget_id == 1U) {
bool needs_sudo = is_system_protected_path(pending_delete_path);
if (needs_sudo && !sys_is_root()) {
pending_sudo_prompt = true;
char pmsg[127 + 1];
*pmsg = '\0';
str_append(pmsg, "Systemfil: ", sizeof(pmsg));
str_append(pmsg, pending_delete_path, sizeof(pmsg));
widget_user_password_dialog("Sudo-passord kreves", pmsg);
} else {
flint_execute_delete();
}
} else {
*(pending_delete_path + 0) = '\0';
flint_show_status();
}
} else if (ev_type == WIDGET_EVENT_BUTTON_CLICK) {
pending_sudo_prompt = false;
if (ev_widget_id == btn_up_id) {
flint_stop_active_video();
navigate_up_list();
flint_open_folder_in_list(current_list_path);
} else if (ev_widget_id == btn_refresh_id) {
flint_stop_active_video();
widget_user_tree_populate(tree_widget_id, "/");
flint_open_folder_in_list(current_list_path);
} else if (ev_widget_id == btn_delete_id) {
flint_stop_active_video();
flint_request_delete_selected();
} else if (ev_widget_id == btn_stop_id) {
flint_stop_active_video();
if (audio_playing) {
umedia_stop_audio();
audio_playing = false;
}
flint_show_status();
}
} else if (ev_widget_id == tree_widget_id &&
(ev_type == WIDGET_EVENT_TREE_SELECT || ev_type == WIDGET_EVENT_TREE_ACTIVATE)) {
pending_sudo_prompt = false;
char sel_path[MAX_PATH_LEN];
int kind = widget_user_tree_get_selected(tree_widget_id, sel_path, MAX_PATH_LEN);
if (kind == 1) {
flint_stop_active_video();
flint_open_folder_in_list(sel_path);
} else if (kind == 0 && ev_type == WIDGET_EVENT_TREE_ACTIVATE) {
flint_open_file(sel_path);
}
} else if (ev_widget_id == list_widget_id &&
(ev_type == WIDGET_EVENT_TREE_SELECT || ev_type == WIDGET_EVENT_TREE_ACTIVATE)) {
pending_sudo_prompt = false;
char raw_path[MAX_PATH_LEN];
char full_path[MAX_PATH_LEN];
int kind = widget_user_tree_get_selected(list_widget_id, raw_path, MAX_PATH_LEN);
if (kind >= 0) {
flint_resolve_list_item_path(raw_path, full_path);
selected_item_kind = kind;
str_copy(selected_file_path, full_path, MAX_PATH_LEN);
if (kind == 1 && ev_type == WIDGET_EVENT_TREE_ACTIVATE) {
flint_stop_active_video();
flint_open_folder_in_list(full_path);
} else if (kind == 0 && ev_type == WIDGET_EVENT_TREE_ACTIVATE) {
flint_open_file(full_path);
} else if (ev_type == WIDGET_EVENT_TREE_SELECT) {
widget_textbox_clear();
widget_textbox_print("Valgt: ");
widget_textbox_print(full_path);
if (kind == 1) {
widget_textbox_print(" [MAPPE]\nDobbeltklikk for aa aapne.\n");
} else if (is_system_protected_path(full_path)) {
widget_textbox_print(" [SYSTEMFIL - krever sudo for sletting]\n");
} else {
widget_textbox_print(" [FIL]\nDobbeltklikk for aa aapne, eller trykk Slett.\n");
}
io_refresh_screen();
}
}
}
if (io_has_new_key()) {
char c = io_get_char();
if (pending_sudo_prompt) {
if (c == '\n') {
sudo_pw_buf[sudo_pw_len] = '\0';
pending_sudo_prompt = false;
if (sys_sudo_elevate(sudo_pw_buf)) {
flint_execute_delete();
} else {
widget_user_dialog_custom("sudo: Feil passord",
"Sletting av systemfil ble avvist.",
2, "OK", 0x00C62828, NULL, 0, NULL, 0);
flint_show_status();
}
sudo_pw_len = 0;
*sudo_pw_buf = '\0';
} else if (c == 27) {
pending_sudo_prompt = false;
sudo_pw_len = 0;
flint_show_status();
} else if (c == '\b') {
if (sudo_pw_len > 0) sudo_pw_len--;
} else if (c >= 32 && c < 127 && sudo_pw_len + 1U < sizeof(sudo_pw_buf)) {
sudo_pw_buf[sudo_pw_len++] = c;
widget_textbox_put_char(42);
io_refresh_screen();
}
} else {
if (c == 's' || c == 'S') {
flint_stop_active_video();
if (audio_playing) {
umedia_stop_audio();
audio_playing = false;
}
flint_show_status();
} else if (c == 'x' || c == 'X') {
flint_stop_active_video();
flint_request_delete_selected();
} else if (c == '\b') {
flint_stop_active_video();
navigate_up_list();
flint_open_folder_in_list(current_list_path);
}
}
}
if (active_video_handle >= 0) {
flint_draw_video_frame();
}
}
}
