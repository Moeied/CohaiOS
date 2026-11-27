/* =======================================================================
 * FILE: LibSys/Graphics/png_stub.c
 * DESCRIPTION: PNG-dekoder stub for LIBIMG.ELF uten kjerneavhengigheter.
 * ======================================================================= */
#include "img_decoders.h"

static bool png_check_signature(const uint8_t* data, uint32_t size) {
    static const uint8_t png_sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };
    if (!data || size < 8) return false;
    for (uint32_t i = 0; i < 8; i++) {
        if (data[i] != png_sig[i]) return false;
    }
    return true;
}

libimg_image_t* img_decode_png(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator) {
    if (!allocator || !allocator->alloc || !allocator->free) return NULL;
    if (!png_check_signature(data, size)) return NULL;

    /* Stub: Returnerer NULL inntil DEFLATE/IHDR/IDAT-dekoder er implementert */
    return NULL;
}
