/* =======================================================================
 * COHAI-OS VESA VBE HARDWARE DRIVER MODULE
 * Fil: Kernel/Graphics/Drivers/vbe_driver.c
 * ======================================================================= */
#include "video_driver.h"
#include "display_manager.h"
#include <stddef.h>

static vbe_info_t vbe_intern_kopi;

static void vbe_internal_set_pixel(uint32_t x, uint32_t y, uint32_t color) {
    if (vbe_intern_kopi.addr == 0) return;
    uint32_t* fb = (uint32_t *)(uintptr_t)(vbe_intern_kopi.addr);
    fb[y * vbe_intern_kopi.width + x] = color;
}

static void vbe_internal_clear_screen(uint32_t color) {
    if (vbe_intern_kopi.addr == 0) return;
    uint32_t* fb = (uint32_t *)(uintptr_t)(vbe_intern_kopi.addr);
    uint32_t total = vbe_intern_kopi.width * vbe_intern_kopi.height;
    for (uint32_t i = 0; i < total; i++) {
        fb[i] = color;
    }
}

static void vbe_internal_flush(const uint32_t* backbuffer_ptr) {
    if (vbe_intern_kopi.addr == 0 || backbuffer_ptr == NULL) return;
    uint32_t* dest_hardware = (uint32_t *)(uintptr_t)(vbe_intern_kopi.addr);
    uint32_t total_pixels   = vbe_intern_kopi.width * vbe_intern_kopi.height;

    for (uint32_t i = 0; i < total_pixels; i++) {
        dest_hardware[i] = backbuffer_ptr[i];
    }
}

void init_vbe_driver_module(vbe_info_t *vbe) {
    if (!vbe || vbe->addr == 0) return;

    vbe_intern_kopi.width  = vbe->width;
    vbe_intern_kopi.height = vbe->height;
    vbe_intern_kopi.addr   = vbe->addr;
    vbe_intern_kopi.mode   = vbe->mode;

    static video_driver_t vbe_driver;
    vbe_driver.driver_name = "Cohai VESA VBE Linear Framebuffer Driver";
    vbe_driver.width       = vbe->width;
    vbe_driver.height      = vbe->height;
    vbe_driver.bpp         = 32;
    vbe_driver.framebuffer_physical_addr = (uint32_t *)(uintptr_t)(vbe->addr);
    vbe_driver.set_pixel   = vbe_internal_set_pixel;
    vbe_driver.clear_screen = vbe_internal_clear_screen;
    vbe_driver.flush_backbuffer = vbe_internal_flush;

    /* Registrer driveren inn i det agnostiske kjerne-registeret */
    video_driver_register(&vbe_driver);
}


int init_vbe_driver_module_core(void) {
    extern vbe_info_t vbe_info_block;
    vbe_info_t *vbe = &vbe_info_block;
    if (!vbe || vbe->addr == 0) return 0; /* INIT_ERROR */

        vbe_intern_kopi.width  = vbe->width;
    vbe_intern_kopi.height = vbe->height;
    vbe_intern_kopi.addr   = vbe->addr;
    vbe_intern_kopi.mode   = vbe->mode;

    static video_driver_t vbe_driver;
    vbe_driver.driver_name = "Cohai VESA VBE Linear Framebuffer Driver";
    vbe_driver.width       = vbe->width;
    vbe_driver.height      = vbe->height;
    vbe_driver.bpp         = 32;
    vbe_driver.framebuffer_physical_addr = (uint32_t *)(uintptr_t)(vbe->addr);
    vbe_driver.set_pixel   = vbe_internal_set_pixel;
    vbe_driver.clear_screen = vbe_internal_clear_screen;
    vbe_driver.flush_backbuffer = vbe_internal_flush;

    video_driver_register(&vbe_driver);
    return 1; /* INIT_OK */
}
