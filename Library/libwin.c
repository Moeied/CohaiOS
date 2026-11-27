/* Library/libwin.c */
#include "libwin.h"
#include "shared_api.h"

extern volatile shared_bridge_t *boot_api_bridge;
extern void sjekk_og_initialiser_bro(void);

int window_user_create(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return 0;

    boot_api_bridge->gfx.x = x;
    boot_api_bridge->gfx.y = y;
    boot_api_bridge->gfx.size = w;
    boot_api_bridge->gfx.y2 = h;
    boot_api_bridge->gfx.color = farge;
    boot_api_bridge->gfx.str_ptr = ((uint64_t)(uintptr_t)tittel);

    /* Syscall 6 = window_manager_create_window */
    asm volatile ("int $0x80" : : "a"(6) : "memory");

    return 1;
}
