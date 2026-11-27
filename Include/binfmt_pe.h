/* =======================================================================
 * FILE: Include/binfmt_pe.h
 * DESCRIPTION: 64-bit Portable Executable (PE32+ / Windows x64 .exe)
 *              Parser, Base-Relokerer og Import Address Table (IAT) Løser.
 * ======================================================================= */
#ifndef BINFMT_PE_H
#define BINFMT_PE_H

#include <stdint.h>
#include <stdbool.h>
#include "binfmt.h"

bool pe_gjenkjenn(const uint8_t *buffer, uint64_t buffer_bytes);
bool pe_analyser_buffer(const uint8_t *pe_raw_buffer, uint64_t buffer_pages, binfmt_parsed_image_t *out_image);

/* Utfører PE base-relokeringer (.reloc) og løser opp IAT-imports i app_cr3 */
bool pe_reloker_og_koble_imports(const binfmt_parsed_image_t *image,
                                 uint64_t app_cr3,
                                 uint64_t actual_base,
                                 bool bruk_fysisk_oppslag);

#endif /* BINFMT_PE_H */
