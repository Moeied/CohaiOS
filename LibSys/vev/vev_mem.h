#ifndef VEV_MEM_H
#define VEV_MEM_H

#include <stddef.h>
#include <stdint.h>

void* memcpy(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (size_t i = 0; i < n; i++) *(d + i) = *(s + i);
    return dst;
}

void* memset(void* dst, int c, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    for (size_t i = 0; i < n; i++) *(d + i) = (uint8_t)c;
    return dst;
}

void* memmove(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    if (d < s) {
        for (size_t i = 0; i < n; i++) *(d + i) = *(s + i);
    } else if (d > s) {
        for (size_t i = n; i > 0; i--) *(d + i - 1) = *(s + i - 1);
    }
    return dst;
}

int memcmp(const void* a, const void* b, size_t n) {
    const uint8_t* p1 = (const uint8_t*)a;
    const uint8_t* p2 = (const uint8_t*)b;
    for (size_t i = 0; i < n; i++) {
        if (*(p1 + i) != *(p2 + i)) return (int)(*(p1 + i)) - (int)(*(p2 + i));
    }
    return 0;
}

#endif /* VEV_MEM_H */
