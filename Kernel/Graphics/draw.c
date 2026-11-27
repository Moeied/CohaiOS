/* =======================================================================
 * Kernel/Graphics/draw.c - Geometriske primitiver for vindussystemet
 * ======================================================================= */
#include "draw.h"
#include "display_manager.h"

/* -----------------------------------------------------------------------
 * EKSISTERENDE FUNKSJONER
 * ----------------------------------------------------------------------- */
void draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge) {
    for (uint32_t i = 0; i < h; i++) {
        for (uint32_t j = 0; j < w; j++) {
            sys_draw_pixel(x + j, y + i, farge);
        }
    }
}

void draw_rect_outline(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge) {
    if (w == 0 || h == 0) return;
    for (uint32_t j = 0; j < w; j++) {
        sys_draw_pixel(x + j, y, farge);
        sys_draw_pixel(x + j, y + h - 1, farge);
    }
    for (uint32_t i = 0; i < h; i++) {
        sys_draw_pixel(x, y + i, farge);
        sys_draw_pixel(x + w - 1, y + i, farge);
    }
}

void draw_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t farge) {
    int32_t dx = (x1 - x0 >= 0) ? x1 - x0 : x0 - x1;
    int32_t dy = (y1 - y0 >= 0) ? y1 - y0 : y0 - y1;
    int32_t sx = (x0 < x1) ? 1 : -1;
    int32_t sy = (y0 < y1) ? 1 : -1;
    int32_t err = dx - dy;
    uint32_t sikkerhets_teller = 0;

    while (sikkerhets_teller++ < 2000) {
        sys_draw_pixel(x0, y0, farge);
        if (x0 == x1 && y0 == y1) break;
        int32_t e2 = 2 * err;
        if (e2 > -dy) { err -= dy; x0 += sx; }
        if (e2 < dx)  { err += dx; y0 += sy; }
    }
}

void draw_circle(int32_t xc, int32_t yc, int32_t r, uint32_t farge) {
    int32_t x = 0;
    int32_t y = r;
    int32_t d = 3 - 2 * r;

    while (y >= x) {
        sys_draw_pixel(xc + x, yc + y, farge);
        sys_draw_pixel(xc - x, yc + y, farge);
        sys_draw_pixel(xc + x, yc - y, farge);
        sys_draw_pixel(xc - x, yc - y, farge);
        sys_draw_pixel(xc + y, yc + x, farge);
        sys_draw_pixel(xc - y, yc + x, farge);
        sys_draw_pixel(xc + y, yc - x, farge);
        sys_draw_pixel(xc - y, yc - x, farge);
        x++;
        if (d > 0) { y--; d = d + 4 * (x - y) + 10; }
        else { d = d + 4 * x + 6; }
    }
}

/* -----------------------------------------------------------------------
 * 👑 NYE GEOMETRISKE UTVIDELSER
 * ----------------------------------------------------------------------- */

/**
 * @brief Tegner en helt fylt sirkel ved å scanne horisontale linjer.
 */
void draw_circle_filled(int32_t xc, int32_t yc, int32_t r, uint32_t farge) {
    int32_t x = 0;
    int32_t y = r;
    int32_t d = 3 - 2 * r;

    while (y >= x) {
        // Tegner horisontale linjer mellom symmetriske kvadranter
        for (int32_t i = xc - x; i <= xc + x; i++) {
            sys_draw_pixel(i, yc + y, farge);
            sys_draw_pixel(i, yc - y, farge);
        }
        for (int32_t i = xc - y; i <= xc + y; i++) {
            sys_draw_pixel(i, yc + x, farge);
            sys_draw_pixel(i, yc - x, farge);
        }
        x++;
        if (d > 0) { y--; d = d + 4 * (x - y) + 10; }
        else { d = d + 4 * x + 6; }
    }
}

/**
 * @brief Tegner omrisset av et triangel ved hjelp av 3 linjer.
 */
void draw_triangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t farge) {
    draw_line(x0, y0, x1, y1, farge);
    draw_line(x1, y1, x2, y2, farge);
    draw_line(x2, y2, x0, y0, farge);
}

/**
 * @brief Hjelpefunksjon for fylt triangel (Tegner flate bunner)
 */
static void draw_triangle_flat_bottom(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t farge) {
    int32_t dx1 = x1 - x0;
    int32_t dy1 = y1 - y0;
    int32_t dx2 = x2 - x0;
    int32_t dy2 = y2 - y0;

    for (int32_t scanline_y = y0; scanline_y <= y1; scanline_y++) {
        if (dy1 == 0 || dy2 == 0) continue;
        int32_t curx1 = x0 + (scanline_y - y0) * dx1 / dy1;
        int32_t curx2 = x0 + (scanline_y - y0) * dx2 / dy2;

        int32_t start_x = (curx1 < curx2) ? curx1 : curx2;
        int32_t end_x = (curx1 > curx2) ? curx1 : curx2;

        for (int32_t x = start_x; x <= end_x; x++) {
            sys_draw_pixel(x, scanline_y, farge);
        }
    }
}

/**
 * @brief Hjelpefunksjon for fylt triangel (Tegner flate topper)
 */
static void draw_triangle_flat_top(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t farge) {
    int32_t dx1 = x2 - x0;
    int32_t dy1 = y2 - y0;
    int32_t dx2 = x2 - x1;
    int32_t dy2 = y2 - y1;

    for (int32_t scanline_y = y0; scanline_y <= y2; scanline_y++) {
        if (dy1 == 0 || dy2 == 0) continue;
        int32_t curx1 = x2 + (scanline_y - y2) * dx1 / dy1;
        int32_t curx2 = x2 + (scanline_y - y2) * dx2 / dy2;

        int32_t start_x = (curx1 < curx2) ? curx1 : curx2;
        int32_t end_x = (curx1 > curx2) ? curx1 : curx2;

        for (int32_t x = start_x; x <= end_x; x++) {
            sys_draw_pixel(x, scanline_y, farge);
        }
    }
}

/**
 * @brief Sorterer noder og fyller et helt triangel ved hjelp av ren heltallsmatematikk.
 */
void draw_triangle_filled(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t farge) {
    // Sorter punktene etter y-koordinat (y0 <= y1 <= y2)
    int32_t temp;
    if (y0 > y1) { temp = y0; y0 = y1; y1 = temp; temp = x0; x0 = x1; x1 = temp; }
    if (y1 > y2) { temp = y1; y1 = y2; y2 = temp; temp = x1; x1 = x2; x2 = temp; }
    if (y0 > y1) { temp = y0; y0 = y1; y1 = temp; temp = x0; x0 = x1; x1 = temp; }

    if (y1 == y2) {
        draw_triangle_flat_bottom(x0, y0, x1, y1, x2, y2, farge);
    } else if (y0 == y1) {
        draw_triangle_flat_top(x0, y0, x1, y1, x2, y2, farge);
    } else {
        // Del opp triangelet i en flat-bunn og flat-topp del
        int32_t x3 = x0 + ((y1 - y0) * (x2 - x0)) / (y2 - y0);
        draw_triangle_flat_bottom(x0, y0, x1, y1, x3, y1, farge);
        draw_triangle_flat_top(x1, y1, x3, y1, x2, y2, farge);
    }
}

/**
 * @brief Tegner rammen til et avrundet rektangel (fint for moderne GUI-knapper).
 */
void draw_rect_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint32_t farge) {
    // Tegner de rette linjene langs sidene
    draw_line(x + r, y, x + w - r, y, farge);
    draw_line(x + r, y + h - 1, x + w - r, y + h - 1, farge);
    draw_line(x, y + r, x, y + h - r, farge);
    draw_line(x + w - 1, y + r, x + w - 1, y + h - r, farge);

    // Tegner de 4 hjørnebuene ved hjelp av en modifisert sirkelalgoritme
    int32_t cx = 0;
    int32_t cy = r;
    int32_t d = 3 - 2 * r;

    while (cy >= cx) {
        sys_draw_pixel(x + w - r + cx, y + r - cy, farge); // Oppe til høyre
        sys_draw_pixel(x + w - r + cy, y + r - cx, farge);

        sys_draw_pixel(x + r - cx, y + r - cy, farge);     // Oppe til venstre
        sys_draw_pixel(x + r - cy, y + r - cx, farge);

        sys_draw_pixel(x + w - r + cx, y + h - r + cy, farge); // Nede til høyre
        sys_draw_pixel(x + w - r + cy, y + h - r + cx, farge);

        sys_draw_pixel(x + r - cx, y + h - r + cy, farge);     // Nede til venstre
        sys_draw_pixel(x + r - cy, y + h - r + cx, farge);

        cx++;
        if (d > 0) { cy--; d = d + 4 * (cx - cy) + 10; }
        else { d = d + 4 * cx + 6; }
    }
}

/**
 * @brief Tegner et fullstendig fylt avrundet rektangel.
 */
void draw_rect_round_filled(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint32_t farge) {
    // Fyll midtpartiet (rektangelet uten hjørnene)
    draw_rect(x + r, y, w - 2 * r, h, farge);

    // Fyll ut de to manglende side-blokkene
    int32_t cx = 0;
    int32_t cy = r;
    int32_t d = 3 - 2 * r;

    while (cy >= cx) {
        // Topp og bunnhjørner fylles via skannlinjer langs buene
        for (int32_t i = x + r - cx; i < x + r; i++) sys_draw_pixel(i, y + r - cy, farge);
        for (int32_t i = x + w - r; i <= x + w - r + cx; i++) sys_draw_pixel(i, y + r - cy, farge);

        for (int32_t i = x + r - cy; i < x + r; i++) sys_draw_pixel(i, y + r - cx, farge);
        for (int32_t i = x + w - r; i <= x + w - r + cy; i++) sys_draw_pixel(i, y + r - cx, farge);

        for (int32_t i = x + r - cx; i < x + r; i++) sys_draw_pixel(i, y + h - r + cy, farge);
        for (int32_t i = x + w - r; i <= x + w - r + cx; i++) sys_draw_pixel(i, y + h - r + cy, farge);

        for (int32_t i = x + r - cy; i < x + r; i++) sys_draw_pixel(i, y + h - r + cx, farge);
        for (int32_t i = x + w - r; i <= x + w - r + cy; i++) sys_draw_pixel(i, y + h - r + cx, farge);

        cx++;
        if (d > 0) { cy--; d = d + 4 * (cx - cy) + 10; }
        else { d = d + 4 * cx + 6; }
    }
    // Fyller de gjenværende firkantene på venstre og høyre side
    draw_rect(x, y + r, r, h - 2 * r, farge);
    draw_rect(x + w - r, y + r, r, h - 2 * r, farge);
}

void draw_rect_alpha(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, uint8_t alpha) {
    if (alpha == 0U || w == 0U || h == 0U) return;
    if (alpha == 255U) {
        draw_rect(x, y, w, h, farge);
        return;
    }

    uint32_t a     = (uint32_t)alpha;
    uint32_t inv_a = 255U - a;
    uint32_t sr    = (farge >> 16) & 0xFFU;
    uint32_t sg    = (farge >> 8)  & 0xFFU;
    uint32_t sb    =  farge        & 0xFFU;

    for (uint32_t i = 0; i < h; i++) {
        for (uint32_t j = 0; j < w; j++) {
            uint32_t px  = x + j;
            uint32_t py  = y + i;
            uint32_t dst = sys_get_pixel(px, py);

            uint32_t dr = (dst >> 16) & 0xFFU;
            uint32_t dg = (dst >> 8)  & 0xFFU;
            uint32_t db =  dst        & 0xFFU;

            uint32_t r = ((sr * a) + (dr * inv_a)) / 255U;
            uint32_t g = ((sg * a) + (dg * inv_a)) / 255U;
            uint32_t b = ((sb * a) + (db * inv_a)) / 255U;

            sys_draw_pixel(px, py, (r << 16) | (g << 8) | b);
        }
    }
}

