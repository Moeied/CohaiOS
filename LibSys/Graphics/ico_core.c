/* =======================================================================
 * FILE: LibSys/Graphics/ico_core.c
 * DESCRIPTION: Windows Icon (.ico) dekoder for LIBIMG.ELF.
 *              Støtter både innebygd PNG og 32-bit BGRA BMP/DIB-ikoner.
 * ======================================================================= */
#include "img_decoders.h"

#define ICO_HEADER_SIZE         6U
#define ICO_DIR_ENTRY_SIZE      16U
#define ICO_TYPE_ICON           1U
#define BMP_INFO_HEADER_MIN     40U

static uint16_t ico_read_u16_le(const uint8_t* p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t ico_read_u32_le(const uint8_t* p) {
    return (uint32_t)p[0] |
    ((uint32_t)p[1] << 8) |
    ((uint32_t)p[2] << 16) |
    ((uint32_t)p[3] << 24);
}

libimg_image_t* img_decode_ico(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator) {
    if (!data || size < ICO_HEADER_SIZE || !allocator || !allocator->alloc || !allocator->free) {
        return NULL;
    }

    uint16_t reserved = ico_read_u16_le(data + 0);
    uint16_t type     = ico_read_u16_le(data + 2);
    uint16_t count    = ico_read_u16_le(data + 4);

    if (reserved != 0U || type != ICO_TYPE_ICON || count == 0U) {
        return NULL;
    }

    if ((uint32_t)ICO_HEADER_SIZE + ((uint32_t)count * ICO_DIR_ENTRY_SIZE) > size) {
        return NULL;
    }

    /* Velg beste ikonoppføring (foretrekker 32x32 eller størst oppløsning & 32-bit farge) */
    int      best_idx   = -1;
    uint32_t best_score = 0;

    for (uint16_t i = 0; i < count; i++) {
        const uint8_t* ent = data + ICO_HEADER_SIZE + (i * ICO_DIR_ENTRY_SIZE);
        uint32_t w   = (ent[0] == 0U) ? 256U : (uint32_t)ent[0];
        uint32_t h   = (ent[1] == 0U) ? 256U : (uint32_t)ent[1];
        uint16_t bpp = ico_read_u16_le(ent + 6);
        uint32_t img_size   = ico_read_u32_le(ent + 8);
        uint32_t img_offset = ico_read_u32_le(ent + 12);

        if (img_size == 0U || img_offset >= size || (img_offset + img_size) > size) {
            continue;
        }

        uint32_t score = (w * h) + ((uint32_t)bpp * 16U);
        if (w == 32U && h == 32U) score += 50000U;

        if (best_idx < 0 || score > best_score) {
            best_idx   = (int)i;
            best_score = score;
        }
    }

    if (best_idx < 0) return NULL;

    const uint8_t* best_ent = data + ICO_HEADER_SIZE + ((uint32_t)best_idx * ICO_DIR_ENTRY_SIZE);
    uint32_t w          = (best_ent[0] == 0U) ? 256U : (uint32_t)best_ent[0];
    uint32_t h          = (best_ent[1] == 0U) ? 256U : (uint32_t)best_ent[1];
    uint32_t img_size   = ico_read_u32_le(best_ent + 8);
    uint32_t img_offset = ico_read_u32_le(best_ent + 12);
    const uint8_t* payload = data + img_offset;

    /* Tilfelle 1: Innebygd PNG inne i .ico-filen */
    if (img_size >= 8U && payload[0] == 0x89 && payload[1] == 0x50 &&
        payload[2] == 0x4E && payload[3] == 0x47) {
        libimg_image_t* img = img_decode_png(payload, img_size, allocator);
    if (img) img->format = LIBIMG_FMT_ICO;
    return img;
        }

        /* Tilfelle 2: Klassisk 32-bit BGRA BMP/DIB-ikon */
        if (img_size < BMP_INFO_HEADER_MIN) return NULL;
        uint32_t dib_hdr_size = ico_read_u32_le(payload + 0);
    if (dib_hdr_size < BMP_INFO_HEADER_MIN || dib_hdr_size > img_size) return NULL;

    uint32_t bmp_w   = ico_read_u32_le(payload + 4);
    uint32_t bmp_h2  = ico_read_u32_le(payload + 8); /* Dobbel høyde (XOR + AND maske) */
    uint16_t bmp_bpp = ico_read_u16_le(payload + 14);
    uint32_t comp    = ico_read_u32_le(payload + 16);

    if (bmp_w > 0U) w = bmp_w;
    if (bmp_h2 >= 2U) h = bmp_h2 / 2U;

    if (bmp_bpp != 32U || comp != 0U || w == 0U || h == 0U) {
        return NULL;
    }

    uint64_t pixel_bytes = (uint64_t)w * (uint64_t)h * 4ULL;
    if ((uint64_t)dib_hdr_size + pixel_bytes > (uint64_t)img_size) {
        return NULL;
    }

    libimg_image_t* out = (libimg_image_t*)allocator->alloc(sizeof(libimg_image_t));
    if (!out) return NULL;

    uint32_t* pixels = (uint32_t*)allocator->alloc(pixel_bytes);
    if (!pixels) {
        allocator->free(out);
        return NULL;
    }

    const uint8_t* src_rows = payload + dib_hdr_size;
    /* BMP lagrer pikselrader nedenfra og opp (BGRA -> 0xAARRGGBB) */
    for (uint32_t y = 0; y < h; y++) {
        uint32_t src_y = (h - 1U) - y;
        const uint8_t* row = src_rows + (src_y * w * 4U);
        for (uint32_t x = 0; x < w; x++) {
            uint8_t b = row[x * 4U + 0U];
            uint8_t g = row[x * 4U + 1U];
            uint8_t r = row[x * 4U + 2U];
            uint8_t a = row[x * 4U + 3U];
            pixels[y * w + x] = ((uint32_t)a << 24) |
            ((uint32_t)r << 16) |
            ((uint32_t)g << 8)  |
            (uint32_t)b;
        }
    }

    out->format = LIBIMG_FMT_ICO;
    out->width  = w;
    out->height = h;
    out->pixels = pixels;
    return out;
}
