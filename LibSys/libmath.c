/* =======================================================================
 * FILE: LibSys/libmath.c
 * DESCRIPTION: Frittstående, dynamisk matematikkbibliotek (LIBMATH.ELF).
 * ======================================================================= */
#include "libmath.h"

static int32_t math_abs(int32_t x) {
    return (x < 0) ? -x : x;
}

static int32_t math_min(int32_t a, int32_t b) {
    return (a < b) ? a : b;
}

static int32_t math_max(int32_t a, int32_t b) {
    return (a > b) ? a : b;
}

static int32_t math_clamp(int32_t val, int32_t min_val, int32_t max_val) {
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

/* Heltalls-kvadratrot (bit-for-bit algoritme, rask og uten flyttall) */
static uint32_t math_isqrt(uint32_t n) {
    uint32_t res = 0;
    uint32_t bit = 1U << 30;

    while (bit > n) {
        bit >>= 2;
    }

    while (bit != 0) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

static int32_t math_pow_int(int32_t base, uint32_t exp) {
    int32_t result = 1;
    while (exp > 0) {
        if (exp & 1U) {
            result *= base;
        }
        exp >>= 1;
        if (exp > 0) {
            base *= base;
        }
    }
    return result;
}

/* Lineær interpolasjon mellom a og b der t_256 er mellom 0 (0.0) og 256 (1.0) */
static int32_t math_lerp(int32_t a, int32_t b, int32_t t_256) {
    return a + (((b - a) * t_256) >> 8);
}

bool libmath_init(libmath_interface_t* out_api) {
    if (!out_api) return false;

    out_api->abi_version = LIBMATH_ABI_VERSION;
    out_api->struct_size = sizeof(libmath_interface_t);
    out_api->abs         = math_abs;
    out_api->min         = math_min;
    out_api->max         = math_max;
    out_api->clamp       = math_clamp;
    out_api->isqrt       = math_isqrt;
    out_api->pow_int     = math_pow_int;
    out_api->lerp        = math_lerp;

    return true;
}
