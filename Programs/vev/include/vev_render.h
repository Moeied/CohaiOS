/* =======================================================================
 * FILE: Programs/vev/include/vev_render.h
 * DESCRIPTION: Grafisk 2D-tegnemotor for Vev Nettleser (libgfx).
 *              Tegner farget tekst, skalerte overskrifter, bokser,
 *              skillelinjer og museklikkbare lenker.
 * ======================================================================= */
#ifndef VEV_RENDER_H
#define VEV_RENDER_H

#include <stdint.h>
#include <stdbool.h>

/* Stilkoder som kan bakes inn i dokumentbufferet (0x01 + kode + data) */
#define VEV_ESC_STYLE       '\x01'
#define VEV_STYLE_RESET     'R'   /* Standard brødtekst */
#define VEV_STYLE_H1        '1'   /* Stor hvit overskrift (scale 2) */
#define VEV_STYLE_H2        '2'   /* Mellomstor lyseblå overskrift */
#define VEV_STYLE_H3        '3'   /* Uthevet lys overskrift */
#define VEV_STYLE_LINK      'L'   /* Klikkbar lenke (etterfulgt av 1 byte link_idx + 1) */
#define VEV_STYLE_LINK_END  'l'   /* Slutt på klikkbar lenke */
#define VEV_STYLE_HR        'H'   /* Horisontal skillelinje */
#define VEV_STYLE_MUTED     'M'   /* Dempet status-/metatekst */

typedef struct {
    uint32_t x;
    uint32_t y;
    uint32_t w;
    uint32_t h;
} vev_viewport_t;

void vev_render_init(void);
void vev_render_set_viewport(uint32_t x, uint32_t y, uint32_t w, uint32_t h);

/* Tegner toppbanner, bakgrunn og synlig del av dokumentet med libgfx */
void vev_render_draw(const char* title,
                     const char* status,
                     const char* doc_buf,
                     uint32_t doc_len,
                     uint32_t scroll_line,
                     uint32_t* out_total_lines,
                     uint32_t* out_visible_lines);

/* Sjekker om museklikk traff en lenke. Returnerer link_index (0..N-1) eller -1 */
int32_t vev_render_hit_test_link(int32_t mouse_x, int32_t mouse_y);

#endif /* VEV_RENDER_H */
