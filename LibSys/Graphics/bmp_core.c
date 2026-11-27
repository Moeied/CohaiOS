/* =======================================================================
 * FILE: LibSys/Graphics/bmp_core.c
 * DESCRIPTION: Frittstående BMP-dekoder (24-bit og 32-bit ukomprimert)
 *              for LIBIMG.ELF med Allocator-Injection.
 * ======================================================================= */
#include "img_decoders.h"

#pragma pack(push, 1)
typedef struct {
    uint16_t bfType;      /* "BM" = 0x4D42 */
    uint32_t bfSize;
    uint16_t bfReserved1;
    uint16_t bfReserved2;
    uint32_t bfOffBits;
} bmp_file_header_t;

typedef struct {
    uint32_t biSize;
    int32_t  biWidth;
    int32_t  biHeight;
    uint16_t biPlanes;
    uint16_t biBitCount;
    uint32_t biCompression;
    uint32_t biSizeImage;
    int32_t  biXPelsPerMeter;
    int32_t  biYPelsPerMeter;
    uint32_t biClrUsed;
    uint32_t biClrImportant;
} bmp_info_header_t;
#pragma pack(pop)

libimg_image_t* img_decode_bmp(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator) {
    if (!data || size < sizeof(bmp_file_header_t) + sizeof(bmp_info_header_t)) return NULL;
    if (!allocator || !allocator->alloc || !allocator->free) return NULL;

    const bmp_file_header_t* fh = (const bmp_file_header_t*)data;
    if (fh->bfType != 0x4D42) return NULL;

    const bmp_info_header_t* ih = (const bmp_info_header_t*)(data + sizeof(bmp_file_header_t));
    if (ih->biCompression != 0) return NULL;
    if (ih->biBitCount != 24 && ih->biBitCount != 32) return NULL;

    int32_t raw_w = ih->biWidth;
    int32_t raw_h = ih->biHeight;
    if (raw_w <= 0 || raw_h == 0) return NULL;

    bool top_down = (raw_h < 0);
    uint32_t width  = (uint32_t)raw_w;
    uint32_t height = (uint32_t)(top_down ? -raw_h : raw_h);

    uint32_t bytes_per_pixel = ih->biBitCount / 8;
    uint32_t row_stride = ((width * ih->biBitCount + 31) / 32) * 4;

    if (fh->bfOffBits + (row_stride * height) > size) return NULL;

    libimg_image_t* out_img = (libimg_image_t*)allocator->alloc(sizeof(libimg_image_t));
    uint32_t* pixels = (uint32_t*)allocator->alloc(width * height * sizeof(uint32_t));
    if (!out_img || !pixels) {
        if (pixels) allocator->free(pixels);
        if (out_img) allocator->free(out_img);
        return NULL;
    }

    const uint8_t* pixel_src = data + fh->bfOffBits;

    for (uint32_t y = 0; y < height; y++) {
        uint32_t src_y = top_down ? y : (height - 1 - y);
        const uint8_t* row = pixel_src + (src_y * row_stride);

        for (uint32_t x = 0; x < width; x++) {
            const uint8_t* px = row + (x * bytes_per_pixel);
            uint8_t b = px[0];
            uint8_t g = px[1];
            uint8_t r = px[2];
            uint8_t a = (bytes_per_pixel == 4) ? px[3] : 0xFF;

            pixels[y * width + x] = ((uint32_t)a << 24) |
            ((uint32_t)r << 16) |
            ((uint32_t)g << 8)  |
            (uint32_t)b;
        }
    }

    out_img->format = LIBIMG_FMT_BMP;
    out_img->width  = width;
    out_img->height = height;
    out_img->pixels = pixels;
    return out_img;
}
