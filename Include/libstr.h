/* =======================================================================
 * FILE: Include/libstr.h
 * DESCRIPTION: ABI-kontrakt for det dynamiske strengbiblioteket LIBSTR.ELF.
 *              Ren tekst- og tallkonvertering uten skjermavhengigheter.
 * ======================================================================= */
#ifndef LIBSTR_H
#define LIBSTR_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define LIBSTR_ABI_VERSION 1

typedef struct {
    uint32_t abi_version;
    uint32_t struct_size;

    size_t      (*strlen)(const char* str);
    int         (*strcmp)(const char* s1, const char* s2);
    int         (*strncmp)(const char* s1, const char* s2, size_t n);
    char*       (*strcpy)(char* dest, const char* src);
    char*       (*strncpy)(char* dest, const char* src, size_t n);
    const char* (*strstr)(const char* haystack, const char* needle);
    void        (*utoa)(uint32_t val, char* out_buf, uint32_t base);
    void        (*itoa)(int32_t val, char* out_buf, uint32_t base);
    int32_t     (*atoi)(const char* str);
} libstr_interface_t;

#endif /* LIBSTR_H */
