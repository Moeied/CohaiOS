/* =======================================================================
 * FILE: Include/binfmt.h
 * DESCRIPTION: Agnostisk flerformat-kontrakt for kjørbare binærfiler i CohaiOS.
 *              Støtter ELF64, PE32+ (Windows x64 .exe) og Flat Binary (.bin).
 * ======================================================================= */
#ifndef BINFMT_H
#define BINFMT_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    BINFMT_UNKNOWN  = 0,
    BINFMT_ELF64    = 1,
    BINFMT_PE32PLUS = 2,
    BINFMT_FLAT     = 3
} binfmt_type_t;

typedef enum {
    BINFMT_ABI_SYSV  = 0, /* Standard System V AMD64 ABI (CohaiOS ELF / Flat) */
    BINFMT_ABI_WIN64 = 1  /* Microsoft x64 ABI (RCX, RDX, R8, R9 + shadow space) */
} binfmt_abi_t;

/* Beskriver ett lastbart segment/seksjon inne i råfil-bufferen */
typedef struct {
    uint64_t file_offset;    /* Offset i råfil-bufferen */
    uint64_t relative_vaddr; /* Offset relativt til programmets baseadresse */
    uint64_t file_size;      /* Antall bytes i filen (.text / .data / .rdata) */
    uint64_t mem_size;       /* Total størrelse i RAM (inkluderer .bss) */
    uint32_t characteristics;/* Rå seksjonsflagg fra headeren */
} binfmt_segment_info_t;

typedef struct {
    uint64_t offset;         /* Offset til relokeringsseksjon i råfil-bufferen */
    uint64_t size;           /* Størrelse i bytes */
    uint32_t type;           /* SHT_RELA / SHT_REL (ELF) eller DataDirectory-indeks (PE) */
} binfmt_rel_section_t;

#define MAX_BINFMT_SEGMENTS     16
#define MAX_BINFMT_REL_SECTIONS 8

/* Ferdig tolket programoppskrift som leveres til scheduler */
typedef struct {
    binfmt_type_t         format;
    binfmt_abi_t          abi;
    uint16_t              subsystem;      /* PE: 2 = GUI, 3 = CUI (konsoll), 0 = N/A */

    uint8_t*              raw_buffer;
    uint64_t              raw_buffer_pages;
    uint64_t              link_base;      /* Foretrukket base fra headeren (f.eks. ImageBase / min_vaddr) */
    uint64_t              entry_offset;   /* Inngangspunkt relativt til programmets base */
    uint64_t              total_mem_size; /* Totalt minnebehov i RAM for hele bildet */

    uint32_t              segment_count;
    binfmt_segment_info_t segments[MAX_BINFMT_SEGMENTS];

    uint32_t              rel_section_count;
    binfmt_rel_section_t  rel_sections[MAX_BINFMT_REL_SECTIONS];

    /* ELF-spesifikke symboltabeller */
    uint64_t              dynsym_offset;
    uint64_t              dynsym_size;

    /* PE32+-spesifikke Data Directories (RVA og størrelse) */
    uint32_t              pe_reloc_rva;
    uint32_t              pe_reloc_size;
    uint32_t              pe_import_rva;
    uint32_t              pe_import_size;

    bool                  is_valid;
} binfmt_parsed_image_t;

#endif /* BINFMT_H */
