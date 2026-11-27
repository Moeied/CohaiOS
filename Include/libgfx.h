/* Library/libgfx.h - Det universelle brukergrensesnittet */
#ifndef LIBGFX_H
#define LIBGFX_H

#include <stdint.h>
#include "shared_api.h"

/* 👑 DYNAMISK INITIALISERING */
void init_bibliotek_bro(volatile shared_bridge_t *adresse_fra_loader);

/* Generelle grafiske tjenester for brukerland */
void draw_pixel(uint32_t x, uint32_t y, uint32_t color);
void draw_rgba_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t stride, const uint32_t* buf);
void draw_square(uint32_t x, uint32_t y, uint32_t size, uint32_t color);
void draw_line(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t color);

void exit_program(void);

#endif
