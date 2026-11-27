/* =======================================================================
 * FILE: LibSys/Graphics/libimg.c
 * DESCRIPTION: Frittstående, dynamisk bildebibliotek (LIBIMG.ELF).
 *              Samler JPG-, BMP-, PNG- og ICO-dekodere med Allocator-Injection.
 * ======================================================================= */
#include "img_decoders.h"

static libimg_image_t* img_decode_auto(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator) {
    if (!data || size < 4 || !allocator) return NULL;

    /* JPEG: 0xFF 0xD8 */
    if (data[0] == 0xFF && data[1] == 0xD8) {
        return img_decode_jpg(data, size, allocator);
    }

    /* BMP: 'B' 'M' (0x42 0x4D) */
    if (data[0] == 0x42 && data[1] == 0x4D) {
        return img_decode_bmp(data, size, allocator);
    }

    /* PNG: 0x89 'P' 'N' 'G' */
    if (size >= 8 && data[0] == 0x89 && data[1] == 0x50 && data[2] == 0x4E && data[3] == 0x47) {
        return img_decode_png(data, size, allocator);
    }

    /* ICO: Reserved = 0x0000, Type = 0x0001 (1 = Icon) */
    if (size >= 6 && data[0] == 0x00 && data[1] == 0x00 && data[2] == 0x01 && data[3] == 0x00) {
        return img_decode_ico(data, size, allocator);
    }

    return NULL;
}

static void img_free_image(libimg_image_t* img, const libimg_allocator_t* allocator) {
    if (!img || !allocator || !allocator->free) return;
    if (img->pixels) allocator->free(img->pixels);
    allocator->free(img);
}

bool libimg_init(libimg_interface_t* out_api) {
    if (!out_api) return false;
    out_api->abi_version = LIBIMG_ABI_VERSION;
    out_api->struct_size = sizeof(libimg_interface_t);
    out_api->decode_auto = img_decode_auto;
    out_api->decode_jpg  = img_decode_jpg;
    out_api->decode_bmp  = img_decode_bmp;
    out_api->decode_png  = img_decode_png;
    out_api->decode_ico  = img_decode_ico;
    out_api->free_image  = img_free_image;
    return true;
}
