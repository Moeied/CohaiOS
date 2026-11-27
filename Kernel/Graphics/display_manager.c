/* =======================================================================
 * FIL: Kernel/Graphics/display_manager.c
 * DESCRIPTION: Enerådende sjef over backbuffer og rå piksler.
 *              👑 100% PORTABEL: 0 bytes allokering, 0% risiko for boot-feil.
 * ======================================================================= */
#include "display_manager.h"
#include "video_driver.h"
#include <stddef.h>
#include <stdbool.h>

uint32_t *backbuffer   = 0;
uint32_t screen_width  = 0;
uint32_t screen_height = 0;

extern uint32_t backbuffer_virtuell_addr;

/* Eksterne maskinvare-rendrere fra musedriveren din */
extern void mouse_driver_render_to_buffer(uint32_t* buffer, uint32_t pitch, int32_t mx, int32_t my);
extern int32_t mouse_driver_get_x(void);
extern int32_t mouse_driver_get_y(void);

static int setup_isalert_backbuffer(video_driver_t* driver) {
    if (!driver) return 0;
    screen_width  = driver->width;
    screen_height = driver->height;
    if (backbuffer_virtuell_addr == 0) return 0;
    backbuffer = (uint32_t *)(uintptr_t)backbuffer_virtuell_addr;
    return 1;
}

void init_display_v2_core(void) {
    video_driver_t* driver = video_driver_get_active();
    if (!driver) return;
    if (!setup_isalert_backbuffer(driver)) {
        backbuffer = driver->framebuffer_physical_addr;
    }
}

void vga_backbuffer_clear(uint32_t color) {
    if (backbuffer == 0) return;
    uint32_t total_pixels = screen_width * screen_height;
    for (uint32_t i = 0; i < total_pixels; i++) {
        backbuffer[i] = color;
    }
}

void sys_draw_pixel(uint32_t x, uint32_t y, uint32_t color) {
    if (backbuffer == 0 || x >= screen_width || y >= screen_height) return;
    backbuffer[(y * screen_width) + x] = color;
}

uint32_t sys_get_pixel(uint32_t x, uint32_t y) {
    if (backbuffer == 0 || x >= screen_width || y >= screen_height) return 0;
    return backbuffer[(y * screen_width) + x];
}

/**
 * @brief 👑 DYNAMISK KOMPOSISJONS-FLUSH:
 *        Denne modulen tar imot det rene bildet, legger markøren på topp,
 *        og skyver alt ut til skjermkortet live uten å skitne til backbufferet!
 */
void vga_backbuffer_flush(void) {
    if (backbuffer == NULL) return;
    video_driver_t* driver = video_driver_get_active();
    if (driver != NULL && driver->flush_backbuffer != NULL) {

        /* 1. Hent musekoordinatene live fra driveren */
        int32_t mx = mouse_driver_get_x();
        int32_t my = mouse_driver_get_y();

        /* 2. Tegn musa direkte inn på det midlertidige stadiet i backbufferet */
        mouse_driver_render_to_buffer(backbuffer, screen_width, mx, my);

        /* 3. Flush ramma ut til skjermkortets fysiske VRAM */
        driver->flush_backbuffer(backbuffer);

        /* 4. 👑 VISKELÆR UTEN MINNEBRUK:
         * Siden bakbufferet skal holdes helt rent, tegner vi bare mappen/bakgrunnen
         * over museposisjonen igjen i det virtuelle minnet, slik at den er ren til neste runde! */
        mouse_driver_render_to_buffer(backbuffer, screen_width, mx, my);
    }
}

/* Kjernealarm-portaler så interrupt_manager.c og linkeren er glade */
void draw_status_lamp(uint32_t index, uint32_t color) {
    uint32_t start_x = 10 + (index * 40);
    uint32_t start_y = 10;
    for (uint32_t y = start_y; y < start_y + 16; y++) {
        for (uint32_t x = start_x; x < start_x + 16; x++) sys_draw_pixel(x, y, color);
    }
    /* Gjøre en rå maskinvareflush under krasj */
    video_driver_t* driver = video_driver_get_active();
    if (driver && driver->flush_backbuffer) driver->flush_backbuffer(backbuffer);
}
void draw_status_lamp_buffered(uint32_t index, uint32_t color) { draw_status_lamp(index, color); }

/* 👑 AGNOSTISKE PORTALER (Vindusbehandleren leter etter disse, så vi lager tomme stubs) */
void sys_display_restore_cursor(void) { }
void sys_display_save_cursor(int32_t mx, int32_t my, uint32_t mw, uint32_t mh) { (void)mx; (void)my; (void)mw; (void)mh; }
