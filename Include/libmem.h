/* =======================================================================
 * FILE: Include/libmem.h
 * DESCRIPTION: ABI-kontrakt for det dynamiske minnebiblioteket LIBMEM.ELF.
 * ======================================================================= */
#ifndef LIBMEM_H
#define LIBMEM_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define LIBMEM_ABI_VERSION 1

typedef struct {
    uint32_t abi_version;
    uint32_t struct_size;

    void* (*memcpy)(void* dest, const void* src, size_t n);
    void* (*memset)(void* dest, int val, size_t n);
    void* (*memmove)(void* dest, const void* src, size_t n);
    int   (*memcmp)(const void* s1, const void* s2, size_t n);
} libmem_interface_t;

#endif /* LIBMEM_H */
