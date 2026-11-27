/* =======================================================================
 * Kernel/Include/config_parser.h - Universell konfigurasjonsparser
 * ======================================================================= */
#ifndef CONFIG_PARSER_H
#define CONFIG_PARSER_H

#include <stdint.h>
#include <stdbool.h>

/**
 * @brief Henter en strengverdi fra en rå konfigurasjonsbuffer basert på en nøkkel.
 * @param file_buffer Peker til rå-bytes lastet fra disken via read_file.
 * @param buffer_size Størrelsen på konfigurasjonsfilen i bytes.
 * @param key Nøkkelen det skal søkes etter (f.eks. "BG_IMAGE").
 * @param out_value Buffer hvor den funne verdien blir kopiert til.
 * @param max_len Maksimal lengde på ut-bufferen for å hindre buffer overflow.
 * @return true hvis nøkkelen ble funnet, false ellers.
 */
bool config_get_string(const uint8_t* file_buffer, uint32_t buffer_size,
                       const char* key, char* out_value, uint32_t max_len);

/**
 * @brief Henter en numerisk verdi (støtter både 10-tall og 16-tall / hex).
 * @param file_buffer Peker til rå-bytes lastet fra disken.
 * @param buffer_size Størrelsen på konfigurasjonsfilen.
 * @param key Nøkkelen det skal søkes etter (f.eks. "BG_COLOR").
 * @param out_int Peker til variabelen hvor tallet skal lagres.
 * @return true hvis nøkkelen ble funnet og parset, false ellers.
 */
bool config_get_int(const uint8_t* file_buffer, uint32_t buffer_size,
                    const char* key, uint32_t* out_int);

/**
 * @brief Allokerer dynamisk en null-terminert streng tilpasset eksakt verdilengde.
 *        Kaller er ansvarlig for å frigjøre pekeren med memory_manager_free().
 */
char* config_get_string_alloc(const uint8_t* file_buffer, uint32_t buffer_size, const char* key);


#endif
