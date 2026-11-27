/* Include/image_decoder.h */
#ifndef IMAGE_DECODER_H
#define IMAGE_DECODER_H

#include <stdint.h>
#include <stdbool.h>

typedef enum {
    IMG_TYPE_UNKNOWN = 0,
    IMG_TYPE_JPG,
    IMG_TYPE_BMP,
    IMG_TYPE_PNG,
    IMG_TYPE_GIF
} image_type_t;

/* En agnostisk kjerne-struktur for et ferdig dekodet bilde i RAM */
typedef struct decoded_image_t {
    uint32_t      width;
    uint32_t      height;
    image_type_t  type;
    uint32_t*     rgba_pixel_data;
    uint32_t      allocated_bytes;
} decoded_image_t;

/* Hovedtjenester i kjernen (bruker LIBIMG.ELF dynamisk via decode_auto) */
void             image_manager_init(void);
decoded_image_t* image_load_from_buffer(const uint8_t* file_buffer, uint32_t length);
decoded_image_t* image_load_from_file(const char* filepath);
void             image_free(decoded_image_t* img);

/* Blitting-tjeneste (Tegner bildet agnostisk inn på skjerm-backbufferet) */
void draw_image(int32_t x, int32_t y, const decoded_image_t* img);

#endif /* IMAGE_DECODER_H */
