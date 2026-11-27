/* =======================================================================
 * FILE: Library/user_media.c
 * DESCRIPTION: Implementasjon av libumedia.a (INT 0x80 wrapper for lyd/video).
 * ======================================================================= */
#include "user_media.h"
#include <stddef.h>

int umedia_open(const char* path, umedia_info_t* out_info) {
    if (!path) return -1;
    int ret = -1;
    asm volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(60), "b"(((uint64_t)(uintptr_t)path)), "c"(((uint64_t)(uintptr_t)out_info))
        : "memory"
    );
    return ret;
}

int umedia_read_next_frame(int handle, uint32_t* out_rgba_buf, uint32_t max_pixels) {
    if (handle < 0 || !out_rgba_buf || max_pixels == 0) return -1;
    int ret = -1;
    asm volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(61), "b"(((uint64_t)(uintptr_t)handle)), "c"(((uint64_t)(uintptr_t)out_rgba_buf)), "d"(max_pixels)
        : "memory"
    );
    return ret;
}

void umedia_close(int handle) {
    if (handle < 0) return;
    int dummy = 0;
    asm volatile (
        "int $0x80"
        : "=a"(dummy)
        : "a"(62), "b"(((uint64_t)(uintptr_t)handle))
        : "memory"
    );
}

bool umedia_play_audio(const char* path) {
    if (!path) return false;
    int ret = 0;
    asm volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(63), "b"(((uint64_t)(uintptr_t)path))
        : "memory"
    );
    return (ret == 1);
}

void umedia_stop_audio(void) {
    int dummy = 0;
    asm volatile ("int $0x80" : "=a"(dummy) : "a"(21) : "memory");
}

void umedia_set_volume(uint8_t left, uint8_t right) {
    int dummy = 0;
    asm volatile (
        "int $0x80"
        : "=a"(dummy)
        : "a"(22), "b"(((uint64_t)(uintptr_t)left)), "c"(((uint64_t)(uintptr_t)right))
        : "memory"
    );
}
