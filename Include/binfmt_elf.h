/* =======================================================================
 * FILE: Include/binfmt_elf.h
 * DESCRIPTION: 64-bit Executable and Linkable Format (ELF64) Parser Interface.
 *              Bruker den felles binfmt_parsed_image_t-kontrakten.
 * ======================================================================= */
#ifndef BINFMT_ELF_H
#define BINFMT_ELF_H

#include <stdint.h>
#include <stdbool.h>
#include "binfmt.h"

typedef binfmt_segment_info_t elf_segment_info_t;
typedef binfmt_rel_section_t  elf_rel_section_t;
typedef binfmt_parsed_image_t elf_parsed_image_t;

#define MAX_ELF_SEGMENTS     MAX_BINFMT_SEGMENTS
#define MAX_ELF_REL_SECTIONS MAX_BINFMT_REL_SECTIONS

bool elf_gjenkjenn(const uint8_t *buffer);
bool elf_analyser_buffer(const uint8_t *elf_raw_buffer, uint64_t buffer_pages, elf_parsed_image_t *out_image);

#endif /* BINFMT_ELF_H */
