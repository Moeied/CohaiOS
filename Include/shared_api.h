/* =======================================================================
 * FILE: Include/shared_api.h
 * DESCRIPTION: Unified 64-bit Inter-Process Communication Bridge Definitions.
 * ======================================================================= */
#ifndef SHARED_API_H
#define SHARED_API_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint32_t x;
    uint32_t y;
    uint32_t size;
    uint32_t color;
    uint32_t y2;
    uint64_t str_ptr;
} __attribute__((packed)) gfx_payload_t;

typedef struct {
    int32_t  mouse_x;
    int32_t  mouse_y;
    uint32_t left_pressed;
    uint32_t right_pressed;
    uint32_t siste_scancode;
    uint32_t nytt_tastetrykk;

    uint32_t win_alloc_x;
    uint32_t win_alloc_y;
    uint32_t win_alloc_id;
    uint32_t win_event_type;
    uint32_t win_width;
    uint32_t win_height;
    uint32_t middle_pressed;
    int32_t  mouse_wheel_delta;
} __attribute__((packed)) io_payload_t;

typedef struct {
    uint64_t returnert_vaddr;
} __attribute__((packed)) malloc_payload_t;

typedef struct {
    gfx_payload_t    gfx;
    io_payload_t     io;
    malloc_payload_t alloc;
} __attribute__((packed)) shared_bridge_t;

#endif
