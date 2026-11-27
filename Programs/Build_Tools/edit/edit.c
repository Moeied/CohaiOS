#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "libwin.h"
#include "libwidget.h"
#include "libio.h"
#include "user_fs.h"
#include "edit_core.h"
#include "as_core.h"
#include "cc_core.h"

static char g_build_err_msg[127 + 1];
static void ed_build_log_cb(const char* msg) {
    if (!msg) return;
    uint32_t cur = 0; while (g_build_err_msg[cur]) cur++;
    for (uint32_t i = 0; msg[i] && cur + 1U < sizeof(g_build_err_msg); i++) {
        if (msg[i] != '\n' && msg[i] != '\r') g_build_err_msg[cur++] = msg[i];
        else g_build_err_msg[cur++] = ' ';
    }
    g_build_err_msg[cur] = 0;
}


extern void* malloc(uint32_t size);
extern void  free(void* ptr);
extern char  io_get_char(void);

#define MAX_PATH_LEN 128U
#define ED_PAD       6U

static edit_doc_t g_doc;
static char g_current_path[MAX_PATH_LEN] = "/SRC/MAIN.ASM";
static char g_current_dir[MAX_PATH_LEN]  = "/SRC";
static char g_status_left[128] = "Klar. Skriv kode eller bruk Fil -> Apne / Lagre.";
static bool g_has_named_file             = false;
static bool g_saved                      = true;

/* 0=ingen, 1=Apne, 2=Lagre som, 3=Lagre som for Ny fil, 4=Lagre som for Avslutt */
static int  g_pending_fd_mode            = 0;
/* 0=ingen, 1=Ny fil venter pa svar, 2=Avslutt venter pa svar */
static int  g_pending_confirm_action     = 0;

static uint32_t g_last_w = 0, g_last_h = 0, g_last_top = 0, g_last_bot = 0;

/* Meny- og verktøylinje-IDer */
static uint32_t id_m_ny = 0, id_m_apne = 0, id_m_lagre = 0, id_m_lagresom = 0, id_m_slett = 0, id_m_avslutt = 0;
static uint32_t id_m_bygg = 0, id_m_hjelp = 0;
static uint32_t id_t_ny = 0, id_t_apne = 0, id_t_lagre = 0, id_t_lagresom = 0, id_t_bygg = 0, id_t_hjelp = 0;

static uint32_t ed_strlen(const char* s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

static void ed_strcpy(char* dst, const char* src, uint32_t cap) {
    if (!dst || cap == 0) return;
    if (!src) { dst = '\0'; return; }
    uint32_t i = 0;
    while (src[i] != '\0' && i + 1U < cap) { dst[i] = src[i]; i++; }
    dst[i] = '\0';
}

static bool ed_ends_with_ci(const char* s, const char* suf) {
    uint32_t sl = ed_strlen(s), fl = ed_strlen(suf);
    if (sl < fl) return false;
    for (uint32_t i = 0; i < fl; i++) {
        char a = s[sl - fl + i], b = suf[i];
        if (a >= 'a' && a <= 'z') a -= 32;
        if (b >= 'a' && b <= 'z') b -= 32;
        if (a != b) return false;
    }
    return true;
}

static const char* ed_basename(const char* path) {
    if (!path) return "";
    const char* last = path;
    for (uint32_t i = 0; path[i] != '\0'; i++) {
        if (path[i] == '/') last = &path[i + 1];
    }
    return last;
}

static void ed_extract_dir(const char* path, char* out_dir, uint32_t cap) {
    ed_strcpy(out_dir, path, cap);
    uint32_t len = ed_strlen(out_dir);
    while (len > 1U && out_dir[len - 1] != '/') len--;
    if (len <= 1U) ed_strcpy(out_dir, "/", cap);
    else out_dir[len - 1] = '\0';
}

static void ed_update_statusbar(void) {
    char right[64];
    uint32_t p = 0;
    for (uint32_t i = 0; g_current_path[i] != '\0' && p + 36U < sizeof(right); i++) {
        right[p++] = g_current_path[i];
    }
    if (!g_saved) {
        char unsaved[] = {' ','[','U','l','a','g','r','e','t',']',0};
        for (uint32_t i = 0; unsaved[i] != '\0'; i++) right[p++] = unsaved[i];
    }
    char sep[] = {' ','|',' ','L','i','n','j','e','r',':',' ',0};
    for (uint32_t i = 0; sep[i] != '\0'; i++) right[p++] = sep[i];

    uint32_t lines = edit_doc_line_count(&g_doc);
    char num[16]; int ni = 0;
    do { num[ni++] = (char)('0' + (lines % 10U)); lines /= 10U; } while (lines > 0);
    while (ni > 0) right[p++] = num[--ni];
    right[p] = '\0';

    widget_user_statusbar_set_text(g_status_left, right);
}

static void ed_mark_unsaved(void) {
    if (g_saved) {
        g_saved = false;
        g_doc.dirty = true;
        ed_update_statusbar();
    }
}

static void ed_doc_append_char(char c) {
    if (!g_doc.buf) return;
    if (g_doc.len + 2U >= g_doc.cap) return;
    g_doc.buf[g_doc.len++] = c;
    g_doc.buf[g_doc.len] = '\0';
    ed_mark_unsaved();
}

static void ed_doc_backspace(void) {
    if (!g_doc.buf || g_doc.len == 0) return;
    g_doc.len--;
    g_doc.buf[g_doc.len] = '\0';
    ed_mark_unsaved();
}

static void ed_sync_to_textbox(void) {
    widget_textbox_clear();
    if (g_doc.buf && g_doc.len > 0) {
        g_doc.buf[g_doc.len] = '\0';
        widget_textbox_print(g_doc.buf);
    }
    io_refresh_screen();
}

static void ed_relayout(bool force) {
    uint32_t w = 0, h = 0, top = 0, bot = 0;
    widget_user_get_window_size(&w, &h);
    widget_user_get_client_bounds(&top, &bot);
    if (w == 0 || h == 0) return;

    if (!force && w == g_last_w && h == g_last_h && top == g_last_top && bot == g_last_bot) {
        return;
    }
    g_last_w = w; g_last_h = h; g_last_top = top; g_last_bot = bot;

    uint32_t actual_top = (top < 76U) ? 76U : (top + 2U);
    uint32_t content_h = (bot > actual_top + 2U) ? (bot - actual_top - 2U) : 160U;
    uint32_t ed_w = (w > ED_PAD * 2U) ? (w - ED_PAD * 2U) : 300U;
    widget_user_set_bounds(0, ED_PAD, actual_top, ed_w, content_h);
}

static void ed_exit_program(void) {
    asm volatile("int $0x80" : : "a"(10));
    while (1) { asm volatile("pause"); }
}

static void ed_new_file_immediate(void) {
    edit_doc_clear(&g_doc);
    char def_path[] = {'/','S','R','C','/','N','Y','.','A','S','M',0};
    char def_dir[]  = {'/','S','R','C',0};
    char msg[]      = {'N','y',' ','f','i','l',' ','k','l','a','r','.',0};
    ed_strcpy(g_current_path, def_path, MAX_PATH_LEN);
    ed_strcpy(g_current_dir, def_dir, MAX_PATH_LEN);
    g_has_named_file = false;
    g_saved = true;
    g_doc.dirty = false;
    ed_sync_to_textbox();
    ed_strcpy(g_status_left, msg, sizeof(g_status_left));
    ed_update_statusbar();
}

static void ed_request_new_file(void) {
    if (!g_saved) {
        g_pending_confirm_action = 1;
        widget_user_messagebox("Ulagrede endringer",
            "Du har ulagrede endringer. Vil du lagre endringene for du oppretter en ny fil?",
            2, WIDGET_MB_YESNOCANCEL);
        return;
    }
    ed_new_file_immediate();
}

static void ed_request_exit(void) {
    if (!g_saved) {
        g_pending_confirm_action = 2;
        widget_user_messagebox("Ulagrede endringer",
            "Du har ulagrede endringer. Vil du lagre endringene for du avslutter EDIT?",
            2, WIDGET_MB_YESNOCANCEL);
        return;
    }
    ed_exit_program();
}

static void ed_open_path(const char* path) {
    if (!path || *path == '\0') return;
    int32_t sz = ufs_file_size(path);
    if (sz < 0) {
        char err[] = {'F','e','i','l',':',' ','F','a','n','t',' ','i','k','k','e',' ','f','i','l','e','n','.',0};
        ed_strcpy(g_status_left, err, sizeof(g_status_left));
        ed_update_statusbar();
        return;
    }
    uint8_t* tmp = (uint8_t*)malloc((uint32_t)sz + 4U);
    if (!tmp) return;
    int32_t rd = ufs_read_file(path, tmp, (uint32_t)sz);
    if (rd < 0) rd = 0;
    tmp[rd] = '\0';

    edit_doc_load_bytes(&g_doc, tmp, (uint32_t)rd);
    free(tmp);

    ed_strcpy(g_current_path, path, MAX_PATH_LEN);
    ed_extract_dir(path, g_current_dir, MAX_PATH_LEN);
    g_has_named_file = true;
    g_saved = true;
    g_doc.dirty = false;
    ed_sync_to_textbox();

    char pfx[] = {'A','p','n','e','t',':',' ',0};
    ed_strcpy(g_status_left, pfx, sizeof(g_status_left));
    uint32_t p = ed_strlen(g_status_left);
    for (uint32_t i = 0; path[i] && p + 1U < sizeof(g_status_left); i++) g_status_left[p++] = path[i];
    g_status_left[p] = '\0';
    ed_update_statusbar();
}

static bool ed_save_to_path(const char* path) {
    if (!path || *path == '\0') return false;
    ed_strcpy(g_current_path, path, MAX_PATH_LEN);
    ed_extract_dir(path, g_current_dir, MAX_PATH_LEN);
    ufs_make_dir(g_current_dir);

    if (ufs_write_file(g_current_path, (const uint8_t*)g_doc.buf, g_doc.len)) {
        g_has_named_file = true;
        g_saved = true;
        g_doc.dirty = false;
        char pfx[] = {'L','a','g','r','e','t',':',' ',0};
        ed_strcpy(g_status_left, pfx, sizeof(g_status_left));
        uint32_t p = ed_strlen(g_status_left);
        for (uint32_t i = 0; g_current_path[i] && p + 1U < sizeof(g_status_left); i++) {
            g_status_left[p++] = g_current_path[i];
        }
        g_status_left[p] = '\0';
        ed_update_statusbar();
        return true;
    } else {
        char err[] = {'F','e','i','l',' ','v','e','d',' ','l','a','g','r','i','n','g','!',0};
        ed_strcpy(g_status_left, err, sizeof(g_status_left));
        ed_update_statusbar();
        return false;
    }
}

static void ed_do_build(void) {
    if (!g_has_named_file) {
        char sdir[] = {'/','S','R','C',0};
        ufs_make_dir(sdir);
        ufs_write_file(g_current_path, (const uint8_t*)g_doc.buf, g_doc.len);
        g_saved = true;
        g_doc.dirty = false;
    } else {
        ed_save_to_path(g_current_path);
    }

    char out_elf[MAX_PATH_LEN];
    ed_strcpy(out_elf, g_current_path, MAX_PATH_LEN);
    uint32_t l = ed_strlen(out_elf);
    bool is_c_file = false;
    if (l >= 2 && ed_ends_with_ci(out_elf, ".C")) {
        is_c_file = true;
        out_elf[l - 1] = 'E';
        if (l + 2 < MAX_PATH_LEN) { out_elf[l] = 'L'; out_elf[l + 1] = 'F'; out_elf[l + 2] = 0; }
    } else if (l >= 4 && ed_ends_with_ci(out_elf, ".ASM")) {
        out_elf[l - 3] = 'E'; out_elf[l - 2] = 'L'; out_elf[l - 1] = 'F';
    } else if (l + 4 < MAX_PATH_LEN) {
        out_elf[l++] = '.'; out_elf[l++] = 'E'; out_elf[l++] = 'L'; out_elf[l++] = 'F'; out_elf[l] = 0;
    }

    uint8_t* elf_buf = NULL;
    uint32_t elf_size = 0;
    bool build_ok = false;
    *g_build_err_msg = 0;
    if (is_c_file) {
        cc_result_t cres;
        build_ok = cc_compile_to_elf(g_doc.buf, g_doc.len, ed_build_log_cb, &elf_buf, &elf_size, &cres);
    } else {
        as_result_t ares;
        build_ok = as_assemble_to_elf(g_doc.buf, g_doc.len, ed_build_log_cb, &elf_buf, &elf_size, &ares);
    }

    if (build_ok && elf_buf && elf_size > 0) {
        ufs_write_file(out_elf, elf_buf, elf_size);
        free(elf_buf);
        char ok_pfx[] = {'B','Y','G','G',' ','O','K',' ','>',' ',0};
        ed_strcpy(g_status_left, ok_pfx, sizeof(g_status_left));
        uint32_t p = ed_strlen(g_status_left);
        for (uint32_t i = 0; out_elf[i] && p + 1U < sizeof(g_status_left); i++) g_status_left[p++] = out_elf[i];
        g_status_left[p] = 0;
        widget_user_messagebox("Bygging vellykket!", out_elf, 0, 0);
    } else {
        if (elf_buf) free(elf_buf);
        char err_pfx[] = {'B','y','g','g','e','f','e','i','l',' ','i',' ','k','i','l','d','e','k','o','d','e','.',0};
        ed_strcpy(g_status_left, err_pfx, sizeof(g_status_left));
        widget_user_messagebox(is_c_file ? "C-kompileringsfeil" : "Assembleringsfeil",
                               (*g_build_err_msg != 0) ? g_build_err_msg : (is_c_file ? "Sjekk syntaksen i C-koden." : "Sjekk syntaksen i ASM-koden."), 2, 0);
    }
ed_update_statusbar();
}
int main(void) {
edit_doc_init(&g_doc, 65536U);
window_user_create(80, 44, 780, 500, 0x000F172A, "EDIT - Cohai Code Studio");
widget_user_attach_menubar(0x001E293B, 0x00F8FAFC);
uint32_t m_fil   = widget_user_menubar_add_menu("Fil");
uint32_t m_bygg  = widget_user_menubar_add_menu("Bygg");
uint32_t m_hjelp = widget_user_menubar_add_menu("Hjelp");
id_m_ny       = widget_user_menubar_add_item(m_fil,   "Ny fil");
id_m_apne     = widget_user_menubar_add_item(m_fil,   "Apne fil...");
id_m_lagre    = widget_user_menubar_add_item(m_fil,   "Lagre fil");
id_m_lagresom = widget_user_menubar_add_item(m_fil,   "Lagre som...");
id_m_slett    = widget_user_menubar_add_item(m_fil,   "Slett fil");
id_m_avslutt  = widget_user_menubar_add_item(m_fil,   "Avslutt");
id_m_bygg     = widget_user_menubar_add_item(m_bygg,  "Bygg ELF");
id_m_hjelp    = widget_user_menubar_add_item(m_hjelp, "Om EDIT");
char t_ny[]       = {'N','y',0};
char t_apne[]     = {'A','p','n','e',0};
char t_lagre[]    = {'L','a','g','r','e',0};
char t_lagresom[] = {'L','a','g','r','e',' ','s','o','m',0};
char t_bygg[]     = {'B','y','g','g',' ','E','L','F',0};
char t_hjelp[]    = {'H','j','e','l','p',0};
widget_user_attach_toolbar(0x000F172A);
id_t_ny       = widget_user_toolbar_add_button(t_ny,       0x001E293B, 0x00F8FAFC);
id_t_apne     = widget_user_toolbar_add_button(t_apne,     0x001E293B, 0x0038BDF8);
id_t_lagre    = widget_user_toolbar_add_button(t_lagre,    0x001E293B, 0x004ADE80);
id_t_lagresom = widget_user_toolbar_add_button(t_lagresom, 0x001E293B, 0x00FACC15);
id_t_bygg     = widget_user_toolbar_add_button(t_bygg,     0x001565C0, 0x00FFFFFF);
id_t_hjelp    = widget_user_toolbar_add_button(t_hjelp,    0x001E293B, 0x0094A3B8);
widget_user_attach_statusbar(0x001E293B, 0x00E2E8F0);
widget_user_add_textbox(ED_PAD, 78, 768, 394, "");
ed_relayout(true);
ed_new_file_immediate();
uint32_t tick = 0;
while (1) {
if ((tick++ & 0x0FU) == 0U) {
ed_relayout(false);
}

io_update_input();
if (io_has_new_key()) {
char c = io_get_char();
if (c == '\r' || c == '\n') {
ed_doc_append_char('\n');
widget_textbox_put_char('\n');
ed_update_statusbar();
io_refresh_screen();
} else if (c == '\b' || c == 127) {
ed_doc_backspace();
widget_textbox_put_char('\b');
ed_update_statusbar();
io_refresh_screen();
} else if (c == '\t') {
for (int s = 0; s < 4; s++) {
ed_doc_append_char(' ');
widget_textbox_put_char(' ');
}
io_refresh_screen();
} else if ((uint8_t)c >= 32U && (uint8_t)c <= 126U) {
ed_doc_append_char(c);
widget_textbox_put_char(c);
io_refresh_screen();
}
}

        uint32_t ev_id = 0;
        uint32_t ev = widget_user_poll_event(&ev_id);
        if (ev == WIDGET_EVENT_MENU_CLICK || ev == WIDGET_EVENT_TOOLBAR_CLICK) {
            if (ev_id == id_m_ny || ev_id == id_t_ny) {
                ed_request_new_file();
            } else if (ev_id == id_m_apne || ev_id == id_t_apne) {
                g_pending_fd_mode = 1;
                widget_user_show_filedialog("Apne fil", g_current_dir, "", false);
            } else if (ev_id == id_m_lagre || ev_id == id_t_lagre) {
                if (!g_has_named_file) {
                    g_pending_fd_mode = 2;
                    widget_user_show_filedialog("Lagre fil som", g_current_dir, ed_basename(g_current_path), true);
                } else {
                    ed_save_to_path(g_current_path);
                }
            } else if (ev_id == id_m_lagresom || ev_id == id_t_lagresom) {
                g_pending_fd_mode = 2;
                widget_user_show_filedialog("Lagre fil som", g_current_dir, ed_basename(g_current_path), true);
            } else if (ev_id == id_m_slett) {
                if (g_has_named_file && ufs_delete_file(g_current_path)) {
                    ed_new_file_immediate();
                    char del_msg[] = {'F','i','l',' ','s','l','e','t','t','e','t','.',0};
                    ed_strcpy(g_status_left, del_msg, sizeof(g_status_left));
                    ed_update_statusbar();
                }
            } else if (ev_id == id_m_avslutt) {
                ed_request_exit();
            } else if (ev_id == id_m_bygg || ev_id == id_t_bygg) {
                ed_do_build();
            } else if (ev_id == id_m_hjelp || ev_id == id_t_hjelp) {
                widget_user_messagebox("Cohai Code Studio (EDIT)",
                    "Bruk Apne / Lagre / Lagre som for a bla i mapper og velge filnavn. Klikk Bygg ELF for a kompilere x86_64 ASM direkte til ELF!", 0, 0);
            }
        } else if (ev == WIDGET_EVENT_MSGBOX_RESULT) {
            int act = g_pending_confirm_action;
            g_pending_confirm_action = 0;
            if (act != 0) {
                if (ev_id == WIDGET_ID_YES) {

if (g_has_named_file) {
if (ed_save_to_path(g_current_path)) {
if (act == 1) ed_new_file_immediate();
else if (act == 2) ed_exit_program();
}
} else {
g_pending_fd_mode = (act == 1) ? 3 : 4;
widget_user_show_filedialog("Lagre fil som", g_current_dir, ed_basename(g_current_path), true);
}
} else if (ev_id == WIDGET_ID_NO) { 
if (act == 1) ed_new_file_immediate();
else if (act == 2) ed_exit_program();
}
}
} else if (ev == WIDGET_EVENT_FILEDIALOG_OK) {
char chosen[MAX_PATH_LEN];
int mode = g_pending_fd_mode;
g_pending_fd_mode = 0;
if (widget_user_filedialog_get_path(chosen, sizeof(chosen)) > 0) {
if (mode == 1) {
ed_open_path(chosen);
} else if (mode == 2) {
ed_save_to_path(chosen);
} else if (mode == 3) {
if (ed_save_to_path(chosen)) ed_new_file_immediate();
} else if (mode == 4) {
if (ed_save_to_path(chosen)) ed_exit_program();
}
}
} else if (ev == WIDGET_EVENT_FILEDIALOG_CANCEL) {
g_pending_fd_mode = 0;
}
asm volatile("pause");
}
return 0;
}
