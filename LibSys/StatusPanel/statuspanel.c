#include "statuspanel_abi.h"
#include <stddef.h>

static const statuspanel_host_api_t* g_host  = NULL;
static panel_shared_state_t*         g_state = NULL;
static const startmenu_module_api_t* g_menu  = NULL;

static uint32_t sp_strlen(const char* s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

static void sp_beregn_bar(uint32_t sw, uint32_t sh, uint32_t* bx, uint32_t* by, uint32_t* bw, uint32_t* bh) {
    uint32_t tykk = g_state->tykkelse ? g_state->tykkelse : 40U;
    if (g_state->posisjon == 0U) {
        *bx = 0; *by = (sh > tykk) ? (sh - tykk) : 0; *bw = sw; *bh = tykk;
    } else if (g_state->posisjon == 1U) {
        *bx = 0; *by = 0; *bw = sw; *bh = tykk;
    } else if (g_state->posisjon == 2U) {
        *bx = 0; *by = 0; *bw = tykk; *bh = sh;
    } else {
        *bx = (sw > tykk) ? (sw - tykk) : 0; *by = 0; *bw = tykk; *bh = sh;
    }
}

static void sp_draw_tooltip(uint32_t sw, uint32_t sh, int32_t anchor_x, int32_t anchor_y, uint32_t posisjon, const char* text) {
    if (!g_host || !text || text[0] == '\0') return;
    uint32_t len = sp_strlen(text);
    uint32_t tw = len * 8U + 16U;
    uint32_t th = 22U;
    int32_t tx = anchor_x - (int32_t)(tw / 2U);
    int32_t ty = anchor_y;

    if (posisjon == 0U) {
        ty = anchor_y - (int32_t)th - 6;
    } else if (posisjon == 1U) {
        ty = anchor_y + 6;
    } else if (posisjon == 2U) {
        tx = anchor_x + 6;
        ty = anchor_y - (int32_t)(th / 2U);
    } else {
        tx = anchor_x - (int32_t)tw - 6;
        ty = anchor_y - (int32_t)(th / 2U);
    }

    if (tx < 4) tx = 4;
    if (tx + (int32_t)tw > (int32_t)sw - 4) tx = (int32_t)sw - (int32_t)tw - 4;
    if (ty < 4) ty = 4;
    if (ty + (int32_t)th > (int32_t)sh - 4) ty = (int32_t)sh - (int32_t)th - 4;

    uint32_t ux = (uint32_t)tx;
    uint32_t uy = (uint32_t)ty;
    g_host->draw_rect(ux, uy, tw, th, 0x001E293BU);
    g_host->draw_rect_outline(ux, uy, tw, th, 0x0094A3B8U);
    g_host->print_streng(ux + 8U, uy + 7U, text, 0x00F8FAFCU);

    if (posisjon == 0U && anchor_x >= (int32_t)ux + 6 && anchor_x <= (int32_t)(ux + tw - 6)) {
        g_host->draw_rect((uint32_t)(anchor_x - 3), uy + th, 6U, 2U, 0x001E293BU);
        g_host->draw_rect((uint32_t)(anchor_x - 1), uy + th + 2U, 2U, 2U, 0x0094A3B8U);
    } else if (posisjon == 1U && anchor_x >= (int32_t)ux + 6 && anchor_x <= (int32_t)(ux + tw - 6)) {
        g_host->draw_rect((uint32_t)(anchor_x - 3), uy - 2U, 6U, 2U, 0x001E293BU);
        g_host->draw_rect((uint32_t)(anchor_x - 1), uy - 4U, 2U, 2U, 0x0094A3B8U);
    }
}

static void sp_bind_host(const statuspanel_host_api_t* host,
                         panel_shared_state_t* state,
                         const startmenu_module_api_t* start_menu) {
    g_host  = host;
    g_state = state;
    g_menu  = start_menu;
}

static void sp_draw_panel(void) {
    if (!g_host || !g_state) return;
    uint32_t sw = g_host->get_screen_width();
    uint32_t sh = g_host->get_screen_height();
    uint32_t bx = 0, by = 0, bw = 0, bh = 0;
    sp_beregn_bar(sw, sh, &bx, &by, &bw, &bh);

    uint8_t alpha = g_state->panel_opacity ? g_state->panel_opacity : 215U;
    int32_t mx = g_host->get_mouse_x ? g_host->get_mouse_x() : -1;
    int32_t my = g_host->get_mouse_y ? g_host->get_mouse_y() : -1;

    int hover_idx = -1;
    int32_t tip_ax = 0;
    int32_t tip_ay = 0;

    g_host->draw_rect_alpha(bx, by, bw, bh, g_state->bakgrunnsfarge, alpha);

    if (g_state->posisjon == 0U || g_state->posisjon == 1U) {
        uint32_t border_y = (g_state->posisjon == 0U) ? by : (by + bh - 1U);
        g_host->draw_rect(bx, border_y, bw, 1U, 0x00475569U);

        /* Start-knapp */
        uint32_t start_bg = g_state->meny_aktiv ? 0x001D4ED8U : 0x000F172AU;
        g_host->draw_rect(6U, by + 4U, 86U, bh - 8U, start_bg);
        g_host->draw_rect_outline(6U, by + 4U, 86U, bh - 8U, 0x0038BDF8U);
        if (g_state->start_ikon_handle != NULL) {
            g_host->draw_icon_scaled(g_state->start_ikon_handle, 12U, by + (bh - 20U) / 2U, 20U, 20U);
        }
        g_host->print_streng(38U, by + (bh - 8U) / 2U, "Start", 0x00FFFFFFU);

        /* Kompakte app-ikoner UTEN tekst + hover-boble */
        uint32_t btn_w = 34U;
        uint32_t btn_h = bh - 8U;
        uint32_t icon_sz = 22U;
        uint32_t sx = 102U;
        for (uint32_t i = 0; i < g_state->antall_apper; i++) {
            if (sx + btn_w + 150U > sw) break;
            bool is_hover = (mx >= (int32_t)sx && mx < (int32_t)(sx + btn_w) &&
                             my >= (int32_t)(by + 4U) && my < (int32_t)(by + 4U + btn_h));
            uint32_t bg = is_hover ? 0x00334155U : g_state->apper[i].farge;
            g_host->draw_rect(sx, by + 4U, btn_w, btn_h, bg);
            if (is_hover) {
                g_host->draw_rect_outline(sx, by + 4U, btn_w, btn_h, 0x0038BDF8U);
                hover_idx = (int)i;
                tip_ax = (int32_t)(sx + btn_w / 2U);
                tip_ay = (g_state->posisjon == 0U) ? (int32_t)by : (int32_t)(by + bh);
            }
            uint32_t ix = sx + (btn_w - icon_sz) / 2U;
            uint32_t iy = by + (bh - icon_sz) / 2U;
            if (g_state->apper[i].ikon_handle != NULL) {
                g_host->draw_icon_scaled(g_state->apper[i].ikon_handle, ix, iy, icon_sz, icon_sz);
            } else {
                char init[2] = { g_state->apper[i].visnings_navn[0], '\0' };
                g_host->print_streng(sx + 13U, by + (bh - 8U) / 2U, init, 0x00FFFFFFU);
            }
            sx += btn_w + 6U;
        }

        /* Minne-info til hoyre */
        if (g_host->get_free_mem_mb && g_host->print_tall) {
            uint32_t free_mb = (uint32_t)g_host->get_free_mem_mb();
            g_host->print_streng(sw - 124U, by + (bh - 8U) / 2U, "Fri:", 0x0094A3B8U);
            g_host->print_tall(sw - 86U, by + (bh - 8U) / 2U, free_mb, 0x00E2E8F0U);
            g_host->print_streng(sw - 42U, by + (bh - 8U) / 2U, "MB", 0x0094A3B8U);
        }
    } else {
        /* Sidepanel (venstre / hoyre) */
        uint32_t start_bg = g_state->meny_aktiv ? 0x001D4ED8U : 0x000F172AU;
        g_host->draw_rect(bx + 4U, 6U, bw - 8U, 34U, start_bg);
        g_host->draw_rect_outline(bx + 4U, 6U, bw - 8U, 34U, 0x0038BDF8U);
        if (g_state->start_ikon_handle != NULL) {
            g_host->draw_icon_scaled(g_state->start_ikon_handle, bx + (bw - 22U) / 2U, 12U, 22U, 22U);
        }

        uint32_t sy = 48U;
        uint32_t btn_w = bw - 8U;
        uint32_t btn_h = 34U;
        for (uint32_t i = 0; i < g_state->antall_apper; i++) {
            if (sy + btn_h + 20U > sh) break;
            bool is_hover = (mx >= (int32_t)(bx + 4U) && mx < (int32_t)(bx + 4U + btn_w) &&
                             my >= (int32_t)sy && my < (int32_t)(sy + btn_h));
            g_host->draw_rect(bx + 4U, sy, btn_w, btn_h, is_hover ? 0x00334155U : g_state->apper[i].farge);
            if (is_hover) {
                g_host->draw_rect_outline(bx + 4U, sy, btn_w, btn_h, 0x0038BDF8U);
                hover_idx = (int)i;
                tip_ax = (g_state->posisjon == 2U) ? (int32_t)(bx + bw) : (int32_t)bx;
                tip_ay = (int32_t)(sy + btn_h / 2U);
            }
            if (g_state->apper[i].ikon_handle != NULL) {
                g_host->draw_icon_scaled(g_state->apper[i].ikon_handle, bx + (bw - 22U) / 2U, sy + 6U, 22U, 22U);
            }
            sy += btn_h + 6U;
        }
    }

    if (hover_idx >= 0 && hover_idx < (int)g_state->antall_apper && !g_state->meny_aktiv) {
        sp_draw_tooltip(sw, sh, tip_ax, tip_ay, g_state->posisjon, g_state->apper[hover_idx].visnings_navn);
    }

    if (g_state->meny_aktiv && g_menu && g_menu->draw_menu) {
        g_menu->draw_menu(bx, by, bw, bh);
    }
}

static void sp_mouse_down(uint32_t mx, uint32_t my, uint32_t button) {
    if (!g_host || !g_state || button != 1U) return;
    uint32_t sw = g_host->get_screen_width();
    uint32_t sh = g_host->get_screen_height();
    uint32_t bx = 0, by = 0, bw = 0, bh = 0;
    sp_beregn_bar(sw, sh, &bx, &by, &bw, &bh);

    if (g_state->meny_aktiv && g_menu && g_menu->handle_mouse_down) {
        if (g_menu->handle_mouse_down(mx, my, button, bx, by, bw, bh)) {
            return;
        }
    }

    if (g_state->posisjon == 0U || g_state->posisjon == 1U) {
        if (my < by || my >= by + bh) {
            if (g_state->meny_aktiv) {
                g_state->meny_aktiv = false;
                g_host->sync_widget_geometry();
                g_host->request_redraw();
            }
            return;
        }

        if (mx >= 6U && mx < 92U) {
            g_state->meny_aktiv = !g_state->meny_aktiv;
            g_host->sync_widget_geometry();
            g_host->request_redraw();
            return;
        }

        uint32_t btn_w = 34U;
        uint32_t sx = 102U;
        for (uint32_t i = 0; i < g_state->antall_apper; i++) {
            if (mx >= sx && mx < sx + btn_w) {
                g_state->meny_aktiv = false;
                g_host->sync_widget_geometry();
                g_host->launch_program(g_state->apper[i].program_sti);
                g_host->request_redraw();
                return;
            }
            sx += btn_w + 6U;
        }
    } else {
        if (mx < bx || mx >= bx + bw) {
            if (g_state->meny_aktiv) {
                g_state->meny_aktiv = false;
                g_host->sync_widget_geometry();
                g_host->request_redraw();
            }
            return;
        }
        if (my >= 6U && my < 40U) {
            g_state->meny_aktiv = !g_state->meny_aktiv;
            g_host->sync_widget_geometry();
            g_host->request_redraw();
            return;
        }
        uint32_t sy = 48U;
        for (uint32_t i = 0; i < g_state->antall_apper; i++) {
            if (my >= sy && my < sy + 34U) {
                g_state->meny_aktiv = false;
g_host->sync_widget_geometry();
g_host->launch_program(g_state->apper[i].program_sti);
g_host->request_redraw();
return;
}
sy += 40U;
}
}
}
static void sp_mouse_up(uint32_t mx, uint32_t my, uint32_t button) {
(void)mx; (void)my; (void)button;
}
bool statuspanel_init(statuspanel_module_api_t* out_api) {
if (!out_api) return false;
out_api->abi_version = STATUSPANEL_ABI_VERSION;
out_api->struct_size = sizeof(statuspanel_module_api_t);
out_api->bind_host   = sp_bind_host;
out_api->draw_panel  = sp_draw_panel;
out_api->mouse_down  = sp_mouse_down;
out_api->mouse_up    = sp_mouse_up;
return true;
}
