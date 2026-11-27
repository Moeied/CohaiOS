/* =======================================================================
 * FILE: LibSys/StatusPanel/startmenu.c
 * DESCRIPTION: Selvstendig dynamisk StartMenu-modul (STARTMNU.ELF).
 *              Kan oppgraderes og lastes inn live uten å rekompilere kjernen.
 * ======================================================================= */
#include "statuspanel_abi.h"
#include <stddef.h>

static const statuspanel_host_api_t* g_host  = NULL;
static panel_shared_state_t*         g_state = NULL;

static void sm_bind_host(const statuspanel_host_api_t* host, panel_shared_state_t* state) {
    g_host  = host;
    g_state = state;
}

static void sm_beregn_boks(uint32_t bar_x, uint32_t bar_y, uint32_t bar_w, uint32_t bar_h,
                           uint32_t* out_x, uint32_t* out_y, uint32_t* out_w, uint32_t* out_h) {
    uint32_t m_w = 188U;
    uint32_t m_h = (g_state->antall_apper * 30U) + 125U;
    uint32_t m_x = 5U;
    uint32_t m_y = (g_state->posisjon == 0U) ? (bar_y - m_h - 2U) : (bar_y + bar_h + 2U);

    if (g_state->posisjon == 2U) { m_x = bar_x + bar_w + 2U; m_y = 8U; }
    if (g_state->posisjon == 3U) { m_x = bar_x - m_w - 2U; m_y = 8U; }

    *out_x = m_x;
    *out_y = m_y;
    *out_w = m_w;
    *out_h = m_h;
}

static void sm_draw_menu(uint32_t bar_x, uint32_t bar_y, uint32_t bar_w, uint32_t bar_h) {
    if (!g_host || !g_state || !g_state->meny_aktiv) return;

    uint32_t m_x = 0, m_y = 0, m_w = 0, m_h = 0;
    sm_beregn_boks(bar_x, bar_y, bar_w, bar_h, &m_x, &m_y, &m_w, &m_h);

    /* Gjennomsiktig bakgrunn styrt av menu_opacity */
    g_host->draw_rect_alpha(m_x, m_y, m_w, m_h, 0x00242424U, g_state->menu_opacity);
    g_host->draw_rect_outline(m_x, m_y, m_w, m_h, 0x005A5A5AU);

    uint32_t cur_y = m_y + 8U;
    for (uint32_t i = 0; i < g_state->antall_apper; i++) {
        uint32_t label_x = m_x + 12U;
        if (g_state->apper[i].ikon_handle != NULL) {
            g_host->draw_icon_scaled(g_state->apper[i].ikon_handle, m_x + 10U, cur_y, 18U, 18U);
            label_x = m_x + 34U;
        }
        g_host->print_streng(label_x, cur_y + 1U, g_state->apper[i].visnings_navn, 0x00FFFFFFU);
        g_host->draw_line(m_x + 6U, cur_y + 22U, m_x + m_w - 6U, cur_y + 22U, 0x00444444U);
        cur_y += 30U;
    }

    g_host->print_streng(m_x + 12U, cur_y, "Panel Settings", 0x00A5D6A7U);
    g_host->draw_line(m_x + 6U, cur_y + 22U, m_x + m_w - 6U, cur_y + 22U, 0x00444444U);
    cur_y += 30U;

    g_host->print_streng(m_x + 12U, cur_y, "Reload UI", 0x0080DEEAU);
    g_host->draw_line(m_x + 6U, cur_y + 22U, m_x + m_w - 6U, cur_y + 22U, 0x00444444U);
    cur_y += 30U;

    g_host->print_streng(m_x + 12U, cur_y, "Reload Config", 0x00FFF59DU);
    g_host->draw_line(m_x + 6U, cur_y + 22U, m_x + m_w - 6U, cur_y + 22U, 0x00444444U);
    cur_y += 30U;

    g_host->print_streng(m_x + 12U, cur_y, "Shutdown", 0x00FF5252U);
}

static bool sm_handle_mouse_down(uint32_t mx, uint32_t my, uint32_t button,
                                 uint32_t bar_x, uint32_t bar_y, uint32_t bar_w, uint32_t bar_h) {
    if (!g_host || !g_state || !g_state->meny_aktiv || button != 1U) return false;

    uint32_t m_x = 0, m_y = 0, m_w = 0, m_h = 0;
    sm_beregn_boks(bar_x, bar_y, bar_w, bar_h, &m_x, &m_y, &m_w, &m_h);

    if (mx >= m_x && mx < (m_x + m_w) && my >= m_y && my < (m_y + m_h)) {
        uint32_t rel_y    = my - (m_y + 8U);
        uint32_t item_idx = rel_y / 30U;

        g_state->meny_aktiv = false;
        g_host->sync_widget_geometry();

        if (item_idx < g_state->antall_apper) {
            g_host->launch_program(g_state->apper[item_idx].program_sti);
        } else if (item_idx == g_state->antall_apper) {
            g_host->open_settings();
        } else if (item_idx == g_state->antall_apper + 1U) {
            g_host->reload_ui_modules();
        } else if (item_idx == g_state->antall_apper + 2U) {
            g_host->launch_program("@RELOAD_CFG");
        } else {
            g_host->shutdown_system();
        }
        g_host->request_redraw();
        return true;
    }
    return false;
}

bool startmenu_init(startmenu_module_api_t* out_api) {
    if (!out_api) return false;
    out_api->abi_version       = STATUSPANEL_ABI_VERSION;
    out_api->struct_size       = sizeof(startmenu_module_api_t);
    out_api->bind_host         = sm_bind_host;
    out_api->draw_menu         = sm_draw_menu;
    out_api->handle_mouse_down = sm_handle_mouse_down;
    return true;
}
