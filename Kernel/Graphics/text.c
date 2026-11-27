/* =======================================================================
 * Graphics/text.c - Dedikert grafisk tekst-renderer for CohaiOS
 *                   Delegerer streng- og tallbehandling til LIBSTR.ELF.
 * ======================================================================= */
#include "text.h"
#include "font.h"
#include "display_manager.h"
#include "lib_loader.h"
#include "libstr.h"
#include <stddef.h>

static libstr_interface_t* hent_str_api(void) {
    return (libstr_interface_t*)lib_loader_hent_bibliotek("libstr", sizeof(libstr_interface_t));
}

void print_char(uint32_t x, uint32_t y, char ascii_tegn, uint32_t farge) {
    if (ascii_tegn < 0) return;

    for (int draw_y = 0; draw_y < 16; draw_y++) {
        uint8_t font_linje = vga_font[(uint8_t)ascii_tegn][draw_y];
        for (int draw_x = 0; draw_x < 8; draw_x++) {
            if (font_linje & (0x80 >> draw_x)) {
                sys_draw_pixel(x + draw_x, y + draw_y, farge);
            }
        }
    }
}

void print_streng(uint32_t x, uint32_t y, const char* str, uint32_t farge) {
    if (str == NULL) return;

    uint32_t gjeldende_x = x;
    while (*str != '\0') {
        print_char(gjeldende_x, y, *str, farge);
        gjeldende_x += 8;
        str++;
    }
}

void print_tall(uint32_t x, uint32_t y, uint32_t tall, uint32_t farge) {
    char tall_buffer[16];
    libstr_interface_t* str_api = hent_str_api();

    if (str_api != NULL && str_api->utoa != NULL) {
        str_api->utoa(tall, tall_buffer, 10);
        print_streng(x, y, tall_buffer, farge);
        return;
    }

    /* Enkel reserveløsning dersom disken ikke er montert ennå under tidlig boot */
    int i = 0;
    if (tall == 0) {
        tall_buffer[i++] = '0';
    } else {
        char temp[12];
        int t = 0;
        while (tall > 0 && t < 11) {
            temp[t++] = (tall % 10) + '0';
            tall /= 10;
        }
        while (t > 0) tall_buffer[i++] = temp[--t];
    }
    tall_buffer[i] = '\0';
    print_streng(x, y, tall_buffer, farge);
}

const char* ktext_finn_streng(const char* haystack, const char* needle) {
    libstr_interface_t* str_api = hent_str_api();
    if (str_api != NULL && str_api->strstr != NULL) {
        return str_api->strstr(haystack, needle);
    }
    return NULL;
}
