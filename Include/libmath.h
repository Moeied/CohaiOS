/* =======================================================================
 * FILE: Include/libmath.h
 * DESCRIPTION: ABI-kontrakt for det dynamiske matematikkbiblioteket LIBMATH.ELF.
 *              Ren 32-bits heltalls- og fastpunktsmatematikk uten FPU-krav.
 * ======================================================================= */
#ifndef LIBMATH_H
#define LIBMATH_H

#include <stdint.h>
#include <stdbool.h>

#define LIBMATH_ABI_VERSION 1

typedef struct {
    uint32_t abi_version;
    uint32_t struct_size;

    int32_t  (*abs)(int32_t x);
    int32_t  (*min)(int32_t a, int32_t b);
    int32_t  (*max)(int32_t a, int32_t b);
    int32_t  (*clamp)(int32_t val, int32_t min_val, int32_t max_val);
    uint32_t (*isqrt)(uint32_t n);
    int32_t  (*pow_int)(int32_t base, uint32_t exp);
    int32_t  (*lerp)(int32_t a, int32_t b, int32_t t_256); /* Lineær interpolasjon (t fra 0 til 256) */
} libmath_interface_t;

#endif /* LIBMATH_H */
