/* =======================================================================
 * FILE: Library/libio.c
 * DESCRIPTION: Agnostic Ring 3 Input/Output Library for CohaiOS.
 *              Stotter norsk tastatur med full Shift-tilstand (:, _, ", /).
 * ======================================================================= */

#include <stdint.h>
#include <stdbool.h>
#include "libio.h"
#include "shared_api.h"

extern volatile shared_bridge_t *boot_api_bridge;
extern void sjekk_og_initialiser_bro(void);

static bool g_user_shift = false;

static const char scancode_no_base[] = {
  0,  27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '+', '\\', '\b',
  '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', 'a', '^', '\n',
  0,  'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', 'o', 'a', '|',   0,
  '\'', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '-',   0,   '*',   0,
  ' ',   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0, '<',  0,   0,   0
};

static const char scancode_no_shift[] = {
  0,  27, '!', '"', '#', '$', '%', '&', '/', '(', ')', '=', '?', '`', '\b',
  '\t', 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', 'A', '~', '\n',
  0,  'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', 'O', 'A', '*',   0,
  '*',  'Z', 'X', 'C', 'V', 'B', 'N', 'M', ';', ':', '_',   0,   '*',   0,
  ' ',   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,
  0,   0, '>',  0,   0,   0
};

void io_update_input(void) {
    sjekk_og_initialiser_bro();
    asm volatile ("int $0x80" : : "a"(11) : "memory");
}

void io_refresh_screen(void) {
    sjekk_og_initialiser_bro();
    asm volatile ("int $0x80" : : "a"(12) : "memory");
}

int io_has_new_key(void) {
    sjekk_og_initialiser_bro();
    return boot_api_bridge ? (boot_api_bridge->io.nytt_tastetrykk == 1) : 0;
}

char io_get_char(void) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge || boot_api_bridge->io.nytt_tastetrykk == 0) return 0;

    uint8_t sc = boot_api_bridge->io.siste_scancode;
    boot_api_bridge->io.nytt_tastetrykk = 0;
    boot_api_bridge->io.siste_scancode = 0;

    if (sc == 0x2A || sc == 0x36) { g_user_shift = true;  return 0; }
    if (sc == 0xAA || sc == 0xB6) { g_user_shift = false; return 0; }
    if (sc & 0x80) return 0;

    if (sc == 0x1C) return '\n';
    if (sc == 0x0E) return '\b';

    uint32_t tab_len = (uint32_t)sizeof(scancode_no_base);
    if (sc < tab_len) {
        return g_user_shift ? scancode_no_shift[sc] : scancode_no_base[sc];
    }
    return 0;
}

int32_t io_get_mouse_x(void) { sjekk_og_initialiser_bro(); return boot_api_bridge ? boot_api_bridge->io.mouse_x : 0; }
int32_t io_get_mouse_y(void) { sjekk_og_initialiser_bro(); return boot_api_bridge ? boot_api_bridge->io.mouse_y : 0; }
int io_is_left_clicked(void) { sjekk_og_initialiser_bro(); return boot_api_bridge ? (boot_api_bridge->io.left_pressed == 1) : 0; }

int io_is_right_clicked(void)  { sjekk_og_initialiser_bro(); return boot_api_bridge ? (boot_api_bridge->io.right_pressed == 1) : 0; }
int io_is_middle_clicked(void) { sjekk_og_initialiser_bro(); return boot_api_bridge ? (boot_api_bridge->io.middle_pressed == 1) : 0; }
int32_t io_get_mouse_wheel(void) {
    sjekk_og_initialiser_bro();
    if (!boot_api_bridge) return 0;
    int32_t d = boot_api_bridge->io.mouse_wheel_delta;
    boot_api_bridge->io.mouse_wheel_delta = 0;
    return d;
}
