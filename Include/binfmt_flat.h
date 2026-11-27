/* =======================================================================
 * FILE: Include/binfmt_flat.h
 * DESCRIPTION: Flat Binary (.bin) Parser for CohaiOS.
 *              Støtter både selvbeskrivende CBIN-header og rå maskinkode.
 * ======================================================================= */
#ifndef BINFMT_FLAT_H
#define BINFMT_FLAT_H

#include <stdint.h>
#include <stdbool.h>
#include "binfmt.h"

#define COHAI_FLAT_MAGIC 0x4E494243U /* "CBIN" */

typedef struct {
    uint32_t magic;         /* COHAI_FLAT_MAGIC */
    uint32_t header_size;   /* Størrelse på denne headeren i bytes */
    uint64_t entry_offset;  /* Entry-punkt relativt til starten av koden */
    uint64_t code_size;     /* Antall bytes kode/data i filen */
    uint64_t bss_size;      /* Ekstra null-initialisert .bss-minne i RAM */
} __attribute__((packed)) cohai_flat_header_t;

bool flat_gjenkjenn(const uint8_t *buffer, uint64_t buffer_bytes, const char *filnavn);
bool flat_analyser_buffer(const uint8_t *flat_raw_buffer,
                          uint64_t buffer_pages,
                          const char *filnavn,
                          binfmt_parsed_image_t *out_image);

#endif /* BINFMT_FLAT_H */
