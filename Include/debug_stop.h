/* =======================================================================
 * FILE: Include/debug_stop.h
 * DESCRIPTION: Midlertidig mikro-stopp for stegvis visuell feilsøking.
 *              Tegner en farget firkant på høyre side og fryser CPU.
 * ======================================================================= */
#ifndef DEBUG_STOP_H
#define DEBUG_STOP_H

#include <stdint.h>

extern uint32_t screen_width;
extern void sys_draw_pixel(uint32_t x, uint32_t y, uint32_t color);
extern void vga_backbuffer_flush(void);

#define MICRO_STOP(color) do { \
uint32_t _sx = (screen_width > 80) ? (screen_width - 70) : 10; \
for (uint32_t _y = 20; _y < 70; _y++) { \
    for (uint32_t _x = _sx; _x < _sx + 50; _x++) { \
        sys_draw_pixel(_x, _y, (color)); \
    } \
} \
vga_backbuffer_flush(); \
while (1) { __asm__ volatile ("cli; hlt"); } \
} while (0)

#endif /* DEBUG_STOP_H */
