/* =======================================================================
 * FILE: Kernel/Graphics/StatusPanel.c (DEL 1/4)
 * DESCRIPTION: Tynn kjerne-adapter som kobler dynamiske UI-moduler
 *              (STATUSPNL.ELF og STARTMNU.ELF) til Widgets og STATUS.CFG.
 * ======================================================================= */
#include <stddef.h>
#include <stdbool.h>
#include "StatusPanel.h"
#include "statuspanel_abi.h"
#include "lib_loader.h"
#include "window.h"
#include "window_manager.h"
#include "widget.h"
#include "draw.h"
#include "display_manager.h"
#include "memory_manager.h"
#include "config_parser.h"
#include "disk_manager.h"
#include "resource.h"
#include "text.h"

typedef struct {
    Widget*                   widget;
    panel_shared_state_t      shared;
    uint32_t                  default_posisjon;
    uint32_t                  default_farge;
    uint8_t                   default_panel_opacity;
    uint8_t                   default_menu_opacity;
    char                      aktiv_config_sti[64];
    char                      start_ikon_sti[64];

    statuspanel_module_api_t* panel_mod;
    startmenu_module_api_t*   menu_mod;

    Window*                   settings_win;
    uint32_t                  temp_posisjon;
    uint32_t                  temp_farge;
    uint8_t                   temp_opacity;
} StatusPanelKernelAdapter;

static StatusPanelKernelAdapter adapter = {0};

extern void*    memory_manager_allocate(uint64_t bytes);
extern void     memory_manager_free(void* ptr);
extern uint8_t* disk_read_program_pages(const char* filename, uint32_t* out_pages);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);

extern volatile const char* kjerne_pending_program_sokesti;
extern volatile bool window_manager_needs_update;
extern vbe_info_t vbe_info_block;
extern int32_t mouse_driver_get_x(void);
extern int32_t mouse_driver_get_y(void);

static uint32_t hent_skjerm_bredde(void) { return vbe_info_block.width ? vbe_info_block.width : 1024U; }
static uint32_t hent_skjerm_hoyde(void)  { return vbe_info_block.height ? vbe_info_block.height : 768U; }
static uint64_t hent_brukt_kb(void)      { return memory_manager_get_used_memory() / 1024ULL; }
static uint64_t hent_ledig_mb(void)      { return memory_manager_get_free_memory() / (1024ULL * 1024ULL); }

static void host_draw_icon_scaled(const void* img, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
    resource_draw_icon_scaled((const decoded_image_t*)img, x, y, w, h);
}

static void host_request_redraw(void) { window_manager_needs_update = true; }

static void oppdater_widget_geometri(void) {
    Widget* w = adapter.widget;
    if (!w) return;

    uint32_t sw = hent_skjerm_bredde();
    uint32_t sh = hent_skjerm_hoyde();
    uint32_t tykk = adapter.shared.tykkelse ? adapter.shared.tykkelse : 40U;
    uint32_t meny_hoyde = adapter.shared.meny_aktiv ? ((adapter.shared.antall_apper * 30U) + 125U) : 28U;

    switch (adapter.shared.posisjon) {
        case PANEL_POS_TOP:
            w->x = 0; w->y = 0;
            w->width = sw; w->height = tykk + meny_hoyde;
            break;
        case PANEL_POS_LEFT:
            w->x = 0; w->y = 0;
            w->width = tykk + (adapter.shared.meny_aktiv ? 188U : 0U); w->height = sh;
            break;
        case PANEL_POS_RIGHT:
            w->x = sw - tykk - (adapter.shared.meny_aktiv ? 188U : 0U);
            w->y = 0;
            w->width = tykk + (adapter.shared.meny_aktiv ? 188U : 0U); w->height = sh;
            break;
        case PANEL_POS_BOTTOM:
        default:
            w->x = 0;
            w->y = sh - tykk - meny_hoyde;
            w->width = sw; w->height = tykk + meny_hoyde;
            break;
    }
    w->bakgrunns_farge = adapter.shared.bakgrunnsfarge;
}
/* =======================================================================
 * FILE: Kernel/Graphics/StatusPanel.c (DEL 2/4)
 * ======================================================================= */

static void host_launch_program(const char* sti) {
    if (!sti) return;
    if (sti[0 + 0] == '@' && sti[0 + 1] == 'R') {
        status_panel_reload_config(NULL);
        return;
    }
    kjerne_pending_program_sokesti = sti;
}

static void host_shutdown_system(void) {
    asm volatile ("outw %1, %0" : : "dN"((uint16_t)0xB004), "a"((uint16_t)0x2000));
    asm volatile ("outw %1, %0" : : "dN"((uint16_t)0x604), "a"((uint16_t)0x2000));
    while (1) { asm volatile ("cli; hlt"); }
}

static void status_panel_apne_innstillinger(void);
static void host_reload_ui_modules(void);

static const statuspanel_host_api_t g_host_api = {
    .draw_rect            = draw_rect,
    .draw_rect_alpha      = draw_rect_alpha,
    .draw_rect_outline    = draw_rect_outline,
    .draw_line            = draw_line,
    .print_streng         = print_streng,
    .print_tall           = print_tall,
    .draw_icon_scaled     = host_draw_icon_scaled,
    .get_screen_width     = hent_skjerm_bredde,
    .get_mouse_x          = mouse_driver_get_x,
    .get_mouse_y          = mouse_driver_get_y,
    .get_screen_height    = hent_skjerm_hoyde,
    .get_used_mem_kb      = hent_brukt_kb,
    .get_free_mem_mb      = hent_ledig_mb,
    .launch_program       = host_launch_program,
    .open_settings        = status_panel_apne_innstillinger,
    .reload_ui_modules    = host_reload_ui_modules,
    .shutdown_system      = host_shutdown_system,
    .request_redraw       = host_request_redraw,
    .sync_widget_geometry = oppdater_widget_geometri
};

static void last_eller_koble_ui_moduler(void) {
    if (!adapter.menu_mod) {
        adapter.menu_mod = (startmenu_module_api_t*)lib_loader_hent_bibliotek(
            "STARTMNU", sizeof(startmenu_module_api_t));
    }
    if (!adapter.panel_mod) {
        adapter.panel_mod = (statuspanel_module_api_t*)lib_loader_hent_bibliotek(
            "STATUSPNL", sizeof(statuspanel_module_api_t));
    }
    if (adapter.panel_mod && adapter.panel_mod->bind_host) {
        adapter.panel_mod->bind_host(&g_host_api, &adapter.shared, adapter.menu_mod);
    }
}

static void host_reload_ui_modules(void) {
    adapter.panel_mod = NULL;
    adapter.menu_mod  = NULL;
    lib_loader_avlast_bibliotek("STATUSPNL");
    lib_loader_avlast_bibliotek("STARTMNU");
    last_eller_koble_ui_moduler();
    oppdater_widget_geometri();
    window_manager_needs_update = true;
}

static void frigjor_panel_ikoner(void) {
    if (adapter.shared.start_ikon_handle != NULL) {
        image_free((decoded_image_t*)adapter.shared.start_ikon_handle);
        adapter.shared.start_ikon_handle = NULL;
    }
    for (uint32_t i = 0; i < MAX_PANEL_SNARVEIER; i++) {
        if (adapter.shared.apper[i].ikon_handle != NULL) {
            image_free((decoded_image_t*)adapter.shared.apper[i].ikon_handle);
            adapter.shared.apper[i].ikon_handle = NULL;
        }
    }
}

static uint32_t parse_hex_farge(const char* str) {
    if (!str) return 0x00212121U;
    uint32_t res = 0;
    int idx = 0;
    if (str[0 + 0] == '0' && (str[0 + 1] == 'x' || str[0 + 1] == 'X')) idx = 2;

    while (str[idx] != '\0') {
        char c = str[idx];
        uint32_t v = 0;
        if (c >= '0' && c <= '9') v = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') v = 10U + (uint32_t)(c - 'a');
        else if (c >= 'A' && c <= 'F') v = 10U + (uint32_t)(c - 'A');
        else break;
        res = (res << 4) | v;
        idx++;
    }
    return res;
}

static bool parse_app_linje(const char* raw, panel_app_entry_t* out_app) {
    if (!raw || !out_app) return false;

    int p1 = -1, p2 = -1, p3 = -1;
    for (int i = 0; raw[i] != '\0'; i++) {
        if (raw[i] == '|') {
            if (p1 == -1) p1 = i;
            else if (p2 == -1) p2 = i;
            else if (p3 == -1) { p3 = i; break; }
        }
    }
    if (p1 <= 0 || p2 <= p1 + 1) return false;

    int navn_len = (p1 < 31) ? p1 : 31;
    for (int i = 0; i < navn_len; i++) out_app->visnings_navn[i] = raw[i];
    out_app->visnings_navn[navn_len] = '\0';

    int sti_len = p2 - (p1 + 1);
    if (sti_len > 63) sti_len = 63;
    for (int i = 0; i < sti_len; i++) out_app->program_sti[i] = raw[p1 + 1 + i];
    out_app->program_sti[sti_len] = '\0';

    out_app->farge = parse_hex_farge(&raw[p2 + 1]);
    out_app->ikon_sti[0 + 0] = '\0';
    out_app->ikon_handle = NULL;

    if (p3 > p2 + 1) {
        int ilen = 0;
        while (raw[p3 + 1 + ilen] != '\0' && raw[p3 + 1 + ilen] != '\r' &&
            raw[p3 + 1 + ilen] != '\n' && ilen < 63) {
            out_app->ikon_sti[ilen] = raw[p3 + 1 + ilen];
        ilen++;
            }
            out_app->ikon_sti[ilen] = '\0';
            if (ilen > 0) {
                out_app->ikon_handle = image_load_from_file(out_app->ikon_sti);
            }
    }

    out_app->aktiv = true;
    return true;
}

static const char* finn_seksjon(const uint8_t* buf, uint32_t max_len, const char* tag) {
    for (uint32_t i = 0; i < max_len && buf[i] != '\0'; i++) {
        uint32_t j = 0;
        while (tag[j] != '\0' && (i + j) < max_len && buf[i + j] == (uint8_t)tag[j]) {
            j++;
        }
        if (tag[j] == '\0') return (const char*)&buf[i + j];
    }
    return NULL;
}

/* =======================================================================
 * FILE: Kernel/Graphics/StatusPanel.c (DEL 3/4)
 * ======================================================================= */

static void cfg_append_str(char* out, uint32_t* pos, const char* s) {
    while (*s && *pos < 950U) {
        out[*pos] = *s;
        (*pos)++;
        s++;
    }
}

static void cfg_append_hex(char* out, uint32_t* pos, uint32_t v) {
    cfg_append_str(out, pos, "0x");
    for (int b = 28; b >= 0; b -= 4) {
        uint8_t n = (uint8_t)((v >> b) & 0xFU);
        if (*pos < 950U) {
            out[*pos] = (n < 10U) ? (char)('0' + n) : (char)('A' + (n - 10U));
            (*pos)++;
        }
    }
}

static void cfg_append_u8(char* out, uint32_t* pos, uint8_t v) {
    uint32_t val = (uint32_t)v;
    if (val >= 100U && *pos < 950U) { out[*pos] = (char)('0' + (val / 100U)); (*pos)++; }
    if (val >= 10U  && *pos < 950U) { out[*pos] = (char)('0' + ((val / 10U) % 10U)); (*pos)++; }
    if (*pos < 950U) { out[*pos] = (char)('0' + (val % 10U)); (*pos)++; }
}

static void status_panel_lagre_til_disk(void) {
    char out[1023 + 1];
    uint32_t pos = 0;
    const char* pos_str[3 + 1] = {"bottom", "top", "left", "right"};

    cfg_append_str(out, &pos, "[DEFAULT]\nposition=");
    cfg_append_str(out, &pos, pos_str[adapter.default_posisjon & 3U]);
    cfg_append_str(out, &pos, "\nbgcolor=");
    cfg_append_hex(out, &pos, adapter.default_farge);
    cfg_append_str(out, &pos, "\nheight=40\npanel_opacity=");
    cfg_append_u8(out, &pos, adapter.default_panel_opacity);
    cfg_append_str(out, &pos, "\nmenu_opacity=");
    cfg_append_u8(out, &pos, adapter.default_menu_opacity);
    cfg_append_str(out, &pos, "\n");

    if (adapter.start_ikon_sti[0 + 0] != '\0') {
        cfg_append_str(out, &pos, "starticon=");
        cfg_append_str(out, &pos, adapter.start_ikon_sti);
        cfg_append_str(out, &pos, "\n");
    }

    for (uint32_t i = 0; i < adapter.shared.antall_apper; i++) {
        cfg_append_str(out, &pos, "app");
        cfg_append_u8(out, &pos, (uint8_t)(i + 1U));
        cfg_append_str(out, &pos, "=");
        cfg_append_str(out, &pos, adapter.shared.apper[i].visnings_navn);
        cfg_append_str(out, &pos, "|");
        cfg_append_str(out, &pos, adapter.shared.apper[i].program_sti);
        cfg_append_str(out, &pos, "|");
        cfg_append_hex(out, &pos, adapter.shared.apper[i].farge);
        if (adapter.shared.apper[i].ikon_sti[0 + 0] != '\0') {
            cfg_append_str(out, &pos, "|");
            cfg_append_str(out, &pos, adapter.shared.apper[i].ikon_sti);
        }
        cfg_append_str(out, &pos, "\n");
    }

    cfg_append_str(out, &pos, "\n[USER]\nposition=");
    cfg_append_str(out, &pos, pos_str[adapter.shared.posisjon & 3U]);
    cfg_append_str(out, &pos, "\nbgcolor=");
    cfg_append_hex(out, &pos, adapter.shared.bakgrunnsfarge);
    cfg_append_str(out, &pos, "\npanel_opacity=");
    cfg_append_u8(out, &pos, adapter.shared.panel_opacity);
    cfg_append_str(out, &pos, "\nmenu_opacity=");
    cfg_append_u8(out, &pos, adapter.shared.menu_opacity);
    cfg_append_str(out, &pos, "\n");
    out[pos] = '\0';

    write_file(adapter.aktiv_config_sti, (uint8_t*)out, pos);
}

static void status_panel_settings_draw(Window* win) {
    if (!win) return;
    default_window_draw(win);

    uint32_t wx = win->x;
    uint32_t wy = win->y;

    print_streng(wx + 16, wy + 34, "Posisjon:", 0x00212121);
    const char* pos_navn[3 + 1] = {"Bunn", "Topp", "Venstre", "Hoyre"};
    for (uint32_t i = 0; i < 4; i++) {
        uint32_t bx = wx + 16 + ((i % 2) * 130);
        uint32_t by = wy + 54 + ((i / 2) * 30);
        bool valgt = (adapter.temp_posisjon == i);
        draw_rect(bx, by, 122, 24, valgt ? 0x002E7D32 : 0x00BDBDBD);
        draw_rect_outline(bx, by, 122, 24, 0x00424242);
        print_streng(bx + 16, by + 4, pos_navn[i], valgt ? 0x00FFFFFF : 0x00111111);
    }

    print_streng(wx + 16, wy + 122, "Bakgrunnsfarge:", 0x00212121);
    uint32_t farge_valg[2 + 1] = {0x00212121, 0x001A237E, 0x001B5E20};
    const char* farge_navn[2 + 1] = {"Mork", "Blaa", "Gronn"};
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t bx = wx + 16 + (i * 88);
        uint32_t by = wy + 142;
        bool valgt = (adapter.temp_farge == farge_valg[i]);
        draw_rect(bx, by, 80, 26, farge_valg[i]);
        draw_rect_outline(bx, by, 80, 26, valgt ? 0x00FFFF00 : 0x00424242);
        print_streng(bx + 14, by + 5, farge_navn[i], 0x00FFFFFF);
    }

    print_streng(wx + 16, wy + 178, "Gjennomsiktighet:", 0x00212121);
    uint8_t op_valg[2 + 1] = {175, 215, 255};
    const char* op_navn[2 + 1] = {"Glass", "Halv", "Solid"};
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t bx = wx + 16 + (i * 88);
        uint32_t by = wy + 198;
        bool valgt = (adapter.temp_opacity == op_valg[i]);
        draw_rect(bx, by, 80, 26, valgt ? 0x001565C0 : 0x00BDBDBD);
        draw_rect_outline(bx, by, 80, 26, 0x00424242);
        print_streng(bx + 14, by + 5, op_navn[i], valgt ? 0x00FFFFFF : 0x00111111);
    }

    draw_rect(wx + 16, wy + 240, 76, 28, 0x001565C0);
    print_streng(wx + 42, wy + 246, "OK", 0x00FFFFFF);

    draw_rect(wx + 100, wy + 240, 90, 28, 0x00EF6C00);
    print_streng(wx + 112, wy + 246, "Standard", 0x00FFFFFF);

    draw_rect(wx + 198, wy + 240, 76, 28, 0x00757575);
    print_streng(wx + 212, wy + 246, "Avbryt", 0x00FFFFFF);
}

static void status_panel_settings_mouse_down(Window* win, uint32_t mx, uint32_t my, uint32_t button) {
    if (!win || button != 1) return;
    uint32_t rx = mx - win->x;
    uint32_t ry = my - win->y;

    if (ry <= 24) {
        extern bool is_dragging;
        extern int32_t drag_offset_x;
        extern int32_t drag_offset_y;
        is_dragging = true;
        drag_offset_x = (int32_t)rx;
        drag_offset_y = (int32_t)ry;
        win->is_dragging = 1;
        return;
    }

    for (uint32_t i = 0; i < 4; i++) {
        uint32_t bx = 16 + ((i % 2) * 130);
        uint32_t by = 54 + ((i / 2) * 30);
        if (rx >= bx && rx < bx + 122 && ry >= by && ry < by + 24) {
            adapter.temp_posisjon = i;
            window_manager_needs_update = true;
            return;
        }
    }

    uint32_t farge_valg[2 + 1] = {0x00212121, 0x001A237E, 0x001B5E20};
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t bx = 16 + (i * 88);
        if (rx >= bx && rx < bx + 80 && ry >= 142 && ry < 168) {
            adapter.temp_farge = farge_valg[i];
            window_manager_needs_update = true;
            return;
        }
    }

    uint8_t op_valg[2 + 1] = {175, 215, 255};
    for (uint32_t i = 0; i < 3; i++) {
        uint32_t bx = 16 + (i * 88);
        if (rx >= bx && rx < bx + 80 && ry >= 198 && ry < 224) {
            adapter.temp_opacity = op_valg[i];
            window_manager_needs_update = true;
            return;
        }
    }

    if (rx >= 16 && rx < 92 && ry >= 240 && ry < 268) {
        Window* lukk = adapter.settings_win;
        adapter.settings_win = NULL;
        if (lukk) window_manager_lukk_vindu_ved_peker(lukk);

        adapter.shared.posisjon       = adapter.temp_posisjon;
        adapter.shared.bakgrunnsfarge = adapter.temp_farge;
        adapter.shared.panel_opacity  = adapter.temp_opacity;
        adapter.shared.menu_opacity   = (adapter.temp_opacity <= 235) ? (uint8_t)(adapter.temp_opacity + 20) : 255;
        oppdater_widget_geometri();
        status_panel_lagre_til_disk();
        window_manager_needs_update = true;
        return;
    }

    if (rx >= 100 && rx < 190 && ry >= 240 && ry < 268) {
        Window* lukk = adapter.settings_win;
        adapter.settings_win = NULL;
        if (lukk) window_manager_lukk_vindu_ved_peker(lukk);

        adapter.shared.posisjon       = adapter.default_posisjon;
        adapter.shared.bakgrunnsfarge = adapter.default_farge;
        adapter.shared.panel_opacity  = adapter.default_panel_opacity;
        adapter.shared.menu_opacity   = adapter.default_menu_opacity;
        oppdater_widget_geometri();
        status_panel_lagre_til_disk();
        window_manager_needs_update = true;
        return;
    }

    if (rx >= 198 && rx < 274 && ry >= 240 && ry < 268) {
        Window* lukk = adapter.settings_win;
        adapter.settings_win = NULL;
        if (lukk) window_manager_lukk_vindu_ved_peker(lukk);
        window_manager_needs_update = true;
        return;
    }
}

/* =======================================================================
 * FILE: Kernel/Graphics/StatusPanel.c (DEL 4/4)
 * ======================================================================= */

static void status_panel_apne_innstillinger(void) {
    if (adapter.settings_win != NULL && window_manager_focus_window("Panel Innstillinger")) return;

    adapter.temp_posisjon = adapter.shared.posisjon;
    adapter.temp_farge    = adapter.shared.bakgrunnsfarge;
    adapter.temp_opacity  = adapter.shared.panel_opacity;

    uint32_t sw = hent_skjerm_bredde();
    uint32_t sh = hent_skjerm_hoyde();
    Window* win = window_manager_create_window((sw - 290) / 2, (sh - 285) / 2, 290, 285, 0x00E0E0E0, "Panel Innstillinger");
    if (win != NULL) {
        win->draw       = status_panel_settings_draw;
        win->mouse_down = status_panel_settings_mouse_down;
        adapter.settings_win = win;
        window_manager_needs_update = true;
    }
}

bool status_panel_reload_config(const char* config_sti) {
    const char* sti = (config_sti && *config_sti != '\0') ? config_sti : adapter.aktiv_config_sti;
    if (!sti || *sti == '\0') return false;

    frigjor_panel_ikoner();

    adapter.shared.posisjon       = PANEL_POS_BOTTOM;
    adapter.shared.bakgrunnsfarge = 0x00212121U;
    adapter.shared.tykkelse       = 40U;
    adapter.shared.panel_opacity  = 215U;
    adapter.shared.menu_opacity   = 235U;
    adapter.shared.antall_apper   = 0U;
    adapter.default_posisjon      = PANEL_POS_BOTTOM;
    adapter.default_farge         = 0x00212121U;
    adapter.default_panel_opacity = 215U;
    adapter.default_menu_opacity  = 235U;
    adapter.start_ikon_sti[0 + 0]     = '\0';

    uint32_t cfg_pages = 0;
    uint8_t* cfg_buf = disk_read_program_pages(sti, &cfg_pages);
    if (cfg_buf != NULL) {
        uint32_t buf_bytes = cfg_pages * 4096U;
        char val_str[127 + 1];
        uint32_t val_int = 0;

        if (config_get_string(cfg_buf, buf_bytes, "position", val_str, sizeof(val_str))) {
            if (val_str[0 + 0] == 't' || val_str[0 + 0] == 'T') adapter.shared.posisjon = PANEL_POS_TOP;
            else if (val_str[0 + 0] == 'l' || val_str[0 + 0] == 'L') adapter.shared.posisjon = PANEL_POS_LEFT;
            else if (val_str[0 + 0] == 'r' || val_str[0 + 0] == 'R') adapter.shared.posisjon = PANEL_POS_RIGHT;
            else adapter.shared.posisjon = PANEL_POS_BOTTOM;
        }
        if (config_get_int(cfg_buf, buf_bytes, "bgcolor", &val_int)) adapter.shared.bakgrunnsfarge = val_int;
        if (config_get_int(cfg_buf, buf_bytes, "panel_opacity", &val_int) && val_int <= 255U) adapter.shared.panel_opacity = (uint8_t)val_int;
        if (config_get_int(cfg_buf, buf_bytes, "menu_opacity", &val_int) && val_int <= 255U) adapter.shared.menu_opacity = (uint8_t)val_int;

        adapter.default_posisjon      = adapter.shared.posisjon;
        adapter.default_farge         = adapter.shared.bakgrunnsfarge;
        adapter.default_panel_opacity = adapter.shared.panel_opacity;
        adapter.default_menu_opacity  = adapter.shared.menu_opacity;

        if (config_get_int(cfg_buf, buf_bytes, "height", &val_int) && val_int >= 24U && val_int <= 80U) {
            adapter.shared.tykkelse = val_int;
        }

        if (config_get_string(cfg_buf, buf_bytes, "starticon", val_str, sizeof(val_str))) {
            int k = 0;
            while (val_str[k] != '\0' && val_str[k] != '\r' && val_str[k] != '\n' && k < 63) {
                adapter.start_ikon_sti[k] = val_str[k];
                k++;
            }
            adapter.start_ikon_sti[k] = '\0';
            if (k > 0) adapter.shared.start_ikon_handle = image_load_from_file(adapter.start_ikon_sti);
        }

        char key_buf[15 + 1];
        for (int i = 0; i < (int)MAX_PANEL_SNARVEIER; i++) {
            int num = i + 1;
            key_buf[0 + 0] = 'a'; key_buf[0 + 1] = 'p'; key_buf[0 + 2] = 'p';
            if (num < 10) { key_buf[0 + 3] = (char)('0' + num); key_buf[0 + 4] = '\0'; }
            else { key_buf[0 + 3] = (char)('0' + (num / 10)); key_buf[0 + 4] = (char)('0' + (num % 10)); key_buf[0 + 5] = '\0'; }

            if (config_get_string(cfg_buf, buf_bytes, key_buf, val_str, sizeof(val_str))) {
                if (parse_app_linje(val_str, &adapter.shared.apper[adapter.shared.antall_apper])) {
                    adapter.shared.antall_apper++;
                }
            }
        }

        const char* user_sec = finn_seksjon(cfg_buf, buf_bytes, "[USER]");
        if (user_sec != NULL) {
            uint32_t user_bytes = buf_bytes - (uint32_t)((const uint8_t*)user_sec - cfg_buf);
            if (config_get_string((const uint8_t*)user_sec, user_bytes, "position", val_str, sizeof(val_str))) {
                if (val_str[0 + 0] == 't' || val_str[0 + 0] == 'T') adapter.shared.posisjon = PANEL_POS_TOP;
                else if (val_str[0 + 0] == 'l' || val_str[0 + 0] == 'L') adapter.shared.posisjon = PANEL_POS_LEFT;
                else if (val_str[0 + 0] == 'r' || val_str[0 + 0] == 'R') adapter.shared.posisjon = PANEL_POS_RIGHT;
                else adapter.shared.posisjon = PANEL_POS_BOTTOM;
            }
            if (config_get_int((const uint8_t*)user_sec, user_bytes, "bgcolor", &val_int)) adapter.shared.bakgrunnsfarge = val_int;
            if (config_get_int((const uint8_t*)user_sec, user_bytes, "panel_opacity", &val_int) && val_int <= 255U) adapter.shared.panel_opacity = (uint8_t)val_int;
            if (config_get_int((const uint8_t*)user_sec, user_bytes, "menu_opacity", &val_int) && val_int <= 255U) adapter.shared.menu_opacity = (uint8_t)val_int;
        }

        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)cfg_buf, (uint64_t)cfg_pages);
    }

    last_eller_koble_ui_moduler();
    oppdater_widget_geometri();
    window_manager_needs_update = true;
    return true;
}

Widget* status_panel_load(const char* config_sti) {
    if (adapter.widget != NULL) {
        status_panel_reload_config(config_sti);
        return adapter.widget;
    }

    Widget* w = (Widget*)memory_manager_allocate(sizeof(Widget));
    if (!w) return NULL;

    uint8_t* rens = (uint8_t*)w;
    for (uint32_t i = 0; i < sizeof(Widget); i++) rens[i] = 0;

    w->type       = WIDGET_TYPE_GENERIC;
    w->this       = w;
    w->draw       = status_panel_widget_draw;
    w->mouse_down = status_panel_widget_mouse_down;
    w->mouse_up   = status_panel_widget_mouse_up;

    adapter.widget                = w;
    adapter.shared.meny_aktiv     = false;
    adapter.shared.klikket_indeks = -1;

    const char* bruk_sti = (config_sti && *config_sti != '\0') ? config_sti : "/Config/STATUS.CFG";
    int i = 0;
    while (bruk_sti[i] != '\0' && i < 63) { adapter.aktiv_config_sti[i] = bruk_sti[i]; i++; }
    adapter.aktiv_config_sti[i] = '\0';

    status_panel_reload_config(adapter.aktiv_config_sti);
    return w;
}

void status_panel_unload(void) {
    frigjor_panel_ikoner();
    if (adapter.widget != NULL) {
        memory_manager_free(adapter.widget);
        adapter.widget = NULL;
    }
    adapter.shared.meny_aktiv     = false;
    adapter.shared.antall_apper   = 0;
    adapter.shared.klikket_indeks = -1;
    window_manager_needs_update = true;
}

void status_panel_set_position(uint32_t ny_posisjon) {
    if (ny_posisjon > PANEL_POS_RIGHT) return;
    adapter.shared.posisjon = ny_posisjon;
    oppdater_widget_geometri();
    window_manager_needs_update = true;
}


static void fallback_draw_tooltip(uint32_t sw, uint32_t sh, int32_t anchor_x, int32_t anchor_y, uint32_t posisjon, const char* text) {
    if (!text || text[0] == '\0') return;
    uint32_t len = 0;
    while (text[len] != '\0') len++;
    uint32_t tw = len * 8U + 16U;
    uint32_t th = 22U;
    int32_t tx = anchor_x - (int32_t)(tw / 2U);
    int32_t ty = (posisjon == PANEL_POS_TOP) ? (anchor_y + 6) : (anchor_y - (int32_t)th - 6);

    if (tx < 4) tx = 4;
    if (tx + (int32_t)tw > (int32_t)sw - 4) tx = (int32_t)sw - (int32_t)tw - 4;
    if (ty < 4) ty = 4;
    if (ty + (int32_t)th > (int32_t)sh - 4) ty = (int32_t)sh - (int32_t)th - 4;

    uint32_t ux = (uint32_t)tx;
    uint32_t uy = (uint32_t)ty;
    draw_rect(ux, uy, tw, th, 0x001E293BU);
    draw_rect_outline(ux, uy, tw, th, 0x0094A3B8U);
    print_streng(ux + 8U, uy + 7U, text, 0x00F8FAFCU);

    if (posisjon != PANEL_POS_TOP && anchor_x >= (int32_t)ux + 6 && anchor_x <= (int32_t)(ux + tw - 6)) {
        draw_rect((uint32_t)(anchor_x - 3), uy + th, 6U, 2U, 0x001E293BU);
        draw_rect((uint32_t)(anchor_x - 1), uy + th + 2U, 2U, 2U, 0x0094A3B8U);
    } else if (posisjon == PANEL_POS_TOP && anchor_x >= (int32_t)ux + 6 && anchor_x <= (int32_t)(ux + tw - 6)) {
        draw_rect((uint32_t)(anchor_x - 3), uy - 2U, 6U, 2U, 0x001E293BU);
        draw_rect((uint32_t)(anchor_x - 1), uy - 4U, 2U, 2U, 0x0094A3B8U);
    }
}

static void fallback_draw_panel(void) {
    uint32_t sw = hent_skjerm_bredde();
    uint32_t sh = hent_skjerm_hoyde();
    uint32_t tykk = adapter.shared.tykkelse ? adapter.shared.tykkelse : 40U;
    uint32_t by = (adapter.shared.posisjon == PANEL_POS_TOP) ? 0U : (sh - tykk);
    int32_t mx = mouse_driver_get_x();
    int32_t my = mouse_driver_get_y();

    draw_rect_alpha(0U, by, sw, tykk, adapter.shared.bakgrunnsfarge, adapter.shared.panel_opacity);
    draw_rect_alpha(8U, by + 4U, 88U, tykk - 8U, adapter.shared.meny_aktiv ? 0x00424242U : 0x002E7D32U, 235U);
    if (adapter.shared.start_ikon_handle != NULL) {
        host_draw_icon_scaled(adapter.shared.start_ikon_handle, 12U, by + ((tykk - 22U) / 2U), 22U, 22U);
        print_streng(38U, by + (tykk / 2U) - 8U, "Start", 0x00FFFFFFU);
    } else {
        print_streng(16U, by + (tykk / 2U) - 8U, "COHAI-OS", 0x00FFFFFFU);
    }

    int hover_idx = -1;
    int32_t tip_ax = 0;
    int32_t tip_ay = 0;
    uint32_t btn_w = 34U;
    uint32_t btn_h = tykk - 8U;
    uint32_t icon_sz = 22U;

    for (uint32_t i = 0; i < adapter.shared.antall_apper; i++) {
        uint32_t sx = 104U + (i * (btn_w + 6U));
        if (sx + btn_w + 120U > sw) break;
        bool is_hover = (mx >= (int32_t)sx && mx < (int32_t)(sx + btn_w) &&
                         my >= (int32_t)(by + 4U) && my < (int32_t)(by + 4U + btn_h));
        draw_rect_alpha(sx, by + 4U, btn_w, btn_h, is_hover ? 0x00334155U : adapter.shared.apper[i].farge, 235U);
        if (is_hover) {
            draw_rect_outline(sx, by + 4U, btn_w, btn_h, 0x0038BDF8U);
            hover_idx = (int)i;
            tip_ax = (int32_t)(sx + btn_w / 2U);
            tip_ay = (adapter.shared.posisjon == PANEL_POS_TOP) ? (int32_t)(by + tykk) : (int32_t)by;
        }
        uint32_t ix = sx + (btn_w - icon_sz) / 2U;
        uint32_t iy = by + (tykk - icon_sz) / 2U;
        if (adapter.shared.apper[i].ikon_handle != NULL) {
            host_draw_icon_scaled(adapter.shared.apper[i].ikon_handle, ix, iy, icon_sz, icon_sz);
        } else {
            char init[2] = { adapter.shared.apper[i].visnings_navn[0], '\0' };
            print_streng(sx + 13U, by + (tykk / 2U) - 8U, init, 0x00FFFFFFU);
        }
    }

    if (hover_idx >= 0 && !adapter.shared.meny_aktiv) {
        fallback_draw_tooltip(sw, sh, tip_ax, tip_ay, adapter.shared.posisjon, adapter.shared.apper[hover_idx].visnings_navn);
    }

    if (adapter.shared.meny_aktiv) {
        uint32_t m_w = 188U;
        uint32_t m_h = (adapter.shared.antall_apper * 30U) + 125U;
        uint32_t m_y = (adapter.shared.posisjon == PANEL_POS_TOP) ? (tykk + 2U) : (by - m_h - 2U);
        draw_rect_alpha(5U, m_y, m_w, m_h, 0x00242424U, adapter.shared.menu_opacity);
        draw_rect_outline(5U, m_y, m_w, m_h, 0x005A5A5AU);
        uint32_t cy = m_y + 8U;
        for (uint32_t i = 0; i < adapter.shared.antall_apper; i++) {
            uint32_t lx = 17U;
            if (adapter.shared.apper[i].ikon_handle != NULL) {
                host_draw_icon_scaled(adapter.shared.apper[i].ikon_handle, 15U, cy, 18U, 18U);
                lx = 39U;
            }
            print_streng(lx, cy + 1U, adapter.shared.apper[i].visnings_navn, 0x00FFFFFFU);
            cy += 30U;
        }
        print_streng(17U, cy, "Panel Settings", 0x00A5D6A7U); cy += 30U;
        print_streng(17U, cy, "Reload UI", 0x0080DEEAU); cy += 30U;
        print_streng(17U, cy, "Reload Config", 0x00FFF59DU); cy += 30U;
        print_streng(17U, cy, "Shutdown", 0x00FF5252U);
    }
}

static void fallback_mouse_down(uint32_t mx, uint32_t my, uint32_t button) {
    uint32_t sh = hent_skjerm_hoyde();
    uint32_t tykk = adapter.shared.tykkelse ? adapter.shared.tykkelse : 40U;
    uint32_t by = (adapter.shared.posisjon == PANEL_POS_TOP) ? 0U : (sh - tykk);
    if (button == 1U && adapter.shared.meny_aktiv) {
        uint32_t m_w = 188U;
        uint32_t m_h = (adapter.shared.antall_apper * 30U) + 125U;
        uint32_t m_y = (adapter.shared.posisjon == PANEL_POS_TOP) ? (tykk + 2U) : (by - m_h - 2U);
        if (mx >= 5U && mx < 5U + m_w && my >= m_y && my < m_y + m_h) {
            uint32_t idx = (my - (m_y + 8U)) / 30U;
            adapter.shared.meny_aktiv = false;
            oppdater_widget_geometri();
            if (idx < adapter.shared.antall_apper) host_launch_program(adapter.shared.apper[idx].program_sti);
            else if (idx == adapter.shared.antall_apper) status_panel_apne_innstillinger();
            else if (idx == adapter.shared.antall_apper + 1U) host_reload_ui_modules();
            else if (idx == adapter.shared.antall_apper + 2U) status_panel_reload_config(NULL);
            else host_shutdown_system();
            window_manager_needs_update = true;
            return;
        }
    }
    if (my >= by && my < by + tykk) {
        if (button == 2U && mx > 104U + (adapter.shared.antall_apper * 40U)) {
            status_panel_apne_innstillinger();
            return;
        }
        if (mx >= 8U && mx <= 104U) {
            adapter.shared.meny_aktiv = !adapter.shared.meny_aktiv;
            oppdater_widget_geometri();
            window_manager_needs_update = true;
            return;
        }
        for (uint32_t i = 0; i < adapter.shared.antall_apper; i++) {
            uint32_t sx = 104U + (i * 40U);
            if (mx >= sx && mx < sx + 34U) {
                adapter.shared.meny_aktiv = false;
                oppdater_widget_geometri();
                host_launch_program(adapter.shared.apper[i].program_sti);
                window_manager_needs_update = true;
                return;
            }
        }
    } else if (adapter.shared.meny_aktiv) {
        adapter.shared.meny_aktiv = false;
        oppdater_widget_geometri();
        window_manager_needs_update = true;
    }
}

void status_panel_widget_draw(Widget* self, uint32_t parent_x, uint32_t parent_y) {
    (void)self; (void)parent_x; (void)parent_y;
    if (!adapter.panel_mod) last_eller_koble_ui_moduler();
    if (adapter.panel_mod && adapter.panel_mod->draw_panel) {
        adapter.panel_mod->draw_panel();
    } else {
        fallback_draw_panel();
    }
}

void status_panel_widget_mouse_down(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    (void)self; (void)parent_x; (void)parent_y;
    if (adapter.panel_mod && adapter.panel_mod->mouse_down) {
        adapter.panel_mod->mouse_down(mx, my, button);
    } else {
        fallback_mouse_down(mx, my, button);
    }
}

void status_panel_widget_mouse_up(Widget* self, uint32_t mx, uint32_t my, uint32_t button, uint32_t parent_x, uint32_t parent_y) {
    (void)self; (void)parent_x; (void)parent_y;
    if (adapter.panel_mod && adapter.panel_mod->mouse_up) {
        adapter.panel_mod->mouse_up(mx, my, button);
    }
}
