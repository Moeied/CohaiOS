/* Include/display_manager.h */
#ifndef DISPLAY_MANAGER_H
#define DISPLAY_MANAGER_H

#include <stdint.h>
#include "video_driver.h" // For bakoverkompatibilitet med vbe_info_t hvis nødvendig

void init_display_v2(void);
void vga_backbuffer_clear(uint32_t color);
void vga_backbuffer_flush(void);
void sys_draw_pixel(uint32_t x, uint32_t y, uint32_t color);
uint32_t sys_get_pixel(uint32_t x, uint32_t y);
uint32_t sys_get_pixel(uint32_t x, uint32_t y);

/* Diagnose-lamper for avbrudd og feilsøking */
void draw_status_lamp(uint32_t index, uint32_t color);
void draw_status_lamp_buffered(uint32_t index, uint32_t color);

#endif /* DISPLAY_MANAGER_H */
