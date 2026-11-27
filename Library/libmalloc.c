/* =======================================================================
 * FILE: Library/libmalloc.c
 * DESCRIPTION: Central 64-bit Userland Memory Allocator.
 * ======================================================================= */

#include "shared_api.h"
#include <stdint.h>
#include <stddef.h>

void* malloc(size_t bytes) {
    if (bytes == 0) return NULL;

    uint64_t bro_base = 0;
    asm volatile ("int $0x80" : "=a"(bro_base) : "a"(0ULL) : "memory");
    if (bro_base == 0) return NULL;

    static uint64_t pseudo_teller = 0;
    pseudo_teller = (pseudo_teller + 19ULL) % 300ULL;
    uint64_t tilfeldig_offset = 600ULL + (pseudo_teller * 8ULL);

    volatile uint64_t* hemmelig_retur_slot = (volatile uint64_t*)(uintptr_t)(bro_base + tilfeldig_offset);
    *hemmelig_retur_slot = 0;

    asm volatile (
        "int $0x80"
        :
        : "a"(16ULL), "b"((uint64_t)bytes), "c"(tilfeldig_offset)
        : "memory"
    );

    uint64_t allokert_vaddr = *hemmelig_retur_slot;
    *hemmelig_retur_slot = 0;

    return (void*)(uintptr_t)allokert_vaddr;
}

void free(void* ptr) {
    if (ptr == NULL) return;

    uint64_t bro_base = 0;
    asm volatile ("int $0x80" : "=a"(bro_base) : "a"(0ULL) : "memory");
    if (bro_base == 0) return;

    static uint64_t pseudo_free_teller = 0;
    pseudo_free_teller = (pseudo_free_teller + 23ULL) % 300ULL;
    uint64_t tilfeldig_offset = 600ULL + (pseudo_free_teller * 8ULL);

    volatile uint64_t* hemmelig_free_slot = (volatile uint64_t*)(uintptr_t)(bro_base + tilfeldig_offset);
    *hemmelig_free_slot = (uint64_t)(uintptr_t)ptr;

    asm volatile (
        "int $0x80"
        :
        : "a"(17ULL), "c"(tilfeldig_offset)
        : "memory"
    );

    *hemmelig_free_slot = 0;
}
