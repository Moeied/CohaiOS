#ifndef DRAW_H
#define DRAW_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
    #endif

    /* Eksisterende funksjoner */
    void draw_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge);
void draw_rect_alpha(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, uint8_t alpha);
    void draw_rect_outline(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge);
    void draw_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t farge);
    void draw_circle(int32_t xc, int32_t yc, int32_t r, uint32_t farge);

    /* 👑 NYE UTVIDELSER FOR FREMTIDIG GUI/IKONER */
    void draw_circle_filled(int32_t xc, int32_t yc, int32_t r, uint32_t farge);
    void draw_triangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t farge);
    void draw_triangle_filled(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t farge);
    void draw_rect_round(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint32_t farge);
    void draw_rect_round_filled(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint32_t farge);
    void draw_rect_alpha(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, uint8_t alpha);

    #ifdef __cplusplus
}
#endif

#endif /* DRAW_H */
