#include "libgfx.h"
#include "shared_api.h"

/* Henter pekeren og initialisatoren fra kjernebiblioteket */
extern volatile shared_bridge_t *boot_api_bridge;
extern void sjekk_og_initialiser_bro(void);

void draw_pixel(uint32_t x, uint32_t y, uint32_t color) {
    sjekk_og_initialiser_bro(); /* 👑 Sikrer oppstart uavhengig av bibliotekrekkefølge */
    if (!boot_api_bridge) return;

    boot_api_bridge->gfx.x = x;
    boot_api_bridge->gfx.y = y;
    boot_api_bridge->gfx.color = color;
    asm volatile ("int $0x80" : : "a"(1) : "memory");
}

void draw_square(uint32_t x, uint32_t y, uint32_t size, uint32_t color) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return;

    boot_api_bridge->gfx.x = x;
    boot_api_bridge->gfx.y = y;
    boot_api_bridge->gfx.size = size;
    boot_api_bridge->gfx.color = color;
    asm volatile ("int $0x80" : : "a"(2) : "memory");
}

void draw_line(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t color) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return;

    boot_api_bridge->gfx.x = x1;
    boot_api_bridge->gfx.y = y1;
    boot_api_bridge->gfx.size = x2;
    boot_api_bridge->gfx.y2 = y2;
    boot_api_bridge->gfx.color = color;
    asm volatile ("int $0x80" : : "a"(3) : "memory");
}

void exit_program(void) {
    asm volatile ("int $0x80" : : "a"(10) : "memory");
}

void draw_rgba_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t stride, const uint32_t* buf) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge || !buf || w == 0U || h == 0U) return;

    boot_api_bridge->gfx.x     = x;
    boot_api_bridge->gfx.y     = y;
    boot_api_bridge->gfx.size  = w;
    boot_api_bridge->gfx.y2    = h;
    boot_api_bridge->gfx.color = stride;
    asm volatile ("int $0x80" : : "a"(92ULL), "b"((uint64_t)(uintptr_t)buf) : "memory");
}

void window_user_blit_canvas(uint32_t rel_x, uint32_t rel_y, uint32_t w, uint32_t h, const uint32_t* pixels) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return;

    boot_api_bridge->gfx.x    = rel_x;
    boot_api_bridge->gfx.y    = rel_y;
    boot_api_bridge->gfx.size = w;
    boot_api_bridge->gfx.y2   = h;
    asm volatile ("int $0x80" : : "a"(93ULL), "b"((uint64_t)(uintptr_t)pixels) : "memory");
}
