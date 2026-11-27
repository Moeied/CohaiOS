/* Include/font.h */
#ifndef FONT_H
#define FONT_H

#include <stdint.h>

/* Ekstern deklarasjon av IBM VGA 8x16-fonten */
/* Dette forteller draw.c at tabellen eksisterer i font.c uten å spise opp kjerneplass */
extern const uint8_t vga_font[256][16];

#endif
