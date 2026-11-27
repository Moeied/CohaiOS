/* LibSys/Graphics/img_decoders.h */
#ifndef IMG_DECODERS_H
#define IMG_DECODERS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "libimg.h"

libimg_image_t* img_decode_jpg(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator);
libimg_image_t* img_decode_bmp(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator);
libimg_image_t* img_decode_png(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator);
libimg_image_t* img_decode_ico(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator);

#endif /* IMG_DECODERS_H */
