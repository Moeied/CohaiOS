/* =======================================================================
 * FILE: Programs/Build_Tools/as/as_core.h
 * DESCRIPTION: 64-bit x86-64 To-Pass Assembler og ELF64-generator for COHAI-OS.
 * ======================================================================= */
#ifndef AS_CORE_H
#define AS_CORE_H

#include <stdint.h>
#include <stdbool.h>

typedef void (*as_log_fn)(const char* msg);

typedef struct {
    bool     success;
    uint32_t lines_assembled;
    uint32_t code_bytes;
    uint32_t data_bytes;
    uint32_t symbol_count;
} as_result_t;

/* Assemblerer x86-64 kildekode fra src_text og produserer en ferdig ELF64-binærfil.
 * out_elf_buf allokeres med malloc() og må frigjøres av innringer med free(). */
bool as_assemble_to_elf(const char* src_text,
                        uint32_t src_len,
                        as_log_fn log_cb,
                        uint8_t** out_elf_buf,
                        uint32_t* out_elf_size,
                        as_result_t* out_res);

#endif /* AS_CORE_H */
