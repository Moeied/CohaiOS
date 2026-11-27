/* =======================================================================
 * FILE: Include/libimg.h
 * DESCRIPTION: ABI-kontrakt for det dynamiske bildebiblioteket LIBIMG.ELF.
 *              Støtter JPG, BMP, PNG og ICO med Allocator-Injection.
 * ======================================================================= */
#ifndef LIBIMG_H
#define LIBIMG_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#define LIBIMG_ABI_VERSION 4

typedef enum {
    LIBIMG_FMT_UNKNOWN = 0,
    LIBIMG_FMT_JPG     = 1,
    LIBIMG_FMT_BMP     = 2,
    LIBIMG_FMT_PNG     = 3,
    LIBIMG_FMT_ICO     = 4
} libimg_format_t;

typedef struct {
    void* (*alloc)(uint64_t bytes);
    void  (*free)(void* ptr);
} libimg_allocator_t;

typedef struct {
    libimg_format_t format;
    uint32_t        width;
    uint32_t        height;
    uint32_t*       pixels; /* Dynamisk allokert 32-bit ARGB (0xAARRGGBB) */
} libimg_image_t;

typedef struct {
    uint32_t abi_version;
    uint32_t struct_size;

    /* Dekoder spesifikt eller automatisk gjenkjent bildeformat */
    libimg_image_t* (*decode_auto)(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator);
    libimg_image_t* (*decode_jpg)(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator);
    libimg_image_t* (*decode_bmp)(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator);
    libimg_image_t* (*decode_png)(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator);
    libimg_image_t* (*decode_ico)(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator);

    /* Frigjør et dekodet bilde og dets pikselbuffer */
    void (*free_image)(libimg_image_t* img, const libimg_allocator_t* allocator);
} libimg_interface_t;

#endif /* LIBIMG_H */
