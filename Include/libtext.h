/* =======================================================================
 * Library/libtext.h - Teksttjenester for CohaiOS Brukerland
 * ======================================================================= */
#ifndef LIBTEXT_H
#define LIBTEXT_H

#include <stdint.h>

/**
 * @brief Skriver en streng direkte på skjermen fra Ring 3 via CPU-registre.
 * @param x Startposisjon horisontalt
 * @param y Startposisjon vertikalt
 * @param str Peker til den null-terminerte strengen i minnet
 * @param color Tekstfarge (Hex)
 */
void print_streng(uint32_t x, uint32_t y, const char *str, uint32_t color);

#endif
