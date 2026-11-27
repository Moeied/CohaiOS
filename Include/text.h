/* =======================================================================
 * Include/text.h - Dedikert tekst-subsystem for CohaiOS Ring 0
 * ======================================================================= */
#ifndef KERNEL_TEXT_H
#define KERNEL_TEXT_H

#include <stdint.h>
#include <stddef.h>

/**
 * @brief Tegner et enkelt ASCII-tegn på skjermen basert på VGA-fonten.
 */
void print_char(uint32_t x, uint32_t y, char ascii_tegn, uint32_t farge);

/**
 * @brief Skriver en full null-terminert streng på skjermen (Ren verdi-input!).
 */
void print_streng(uint32_t x, uint32_t y, const char* str, uint32_t farge);

/**
 * @brief Skriver ut et 32-bit tall som ASCII-tekst på skjermen.
 */
void print_tall(uint32_t x, uint32_t y, uint32_t tall, uint32_t farge);

/**
 * @brief Fremtidig utvidelse: Søker etter en delstreng inni en kjerne-streng.
 * @return Peker til der delstrengen starter, eller NULL hvis ikke funnet.
 */
const char* ktext_finn_streng(const char* haystack, const char* needle);

#endif
