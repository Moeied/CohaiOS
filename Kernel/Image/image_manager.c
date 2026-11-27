/* Kernel/Image/image_manager.c */
#include "image_decoder.h"
#include "display_manager.h"
#include "memory_manager.h"
#include "lib_loader.h"
#include "libimg.h"
#include <stddef.h>

extern uint8_t* disk_read_program_pages(const char* filename, uint32_t* out_pages);
extern void*    vmm_alloker_virtuelle_sider(uint64_t antall_sider);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);

/* Allokeringsbro med størrelses-header slik at free() alltid vet om VMM eller heap ble brukt */
typedef struct {
    uint32_t total_bytes;
    uint32_t magic;
} kimg_alloc_header_t;

#define KIMG_ALLOC_MAGIC 0x4B494D47U /* "KIMG" */

static void* kimg_alloc(uint64_t bytes) {
    if (bytes == 0) return NULL;
    uint32_t total = bytes + sizeof(kimg_alloc_header_t);
    kimg_alloc_header_t* hdr = NULL;

    if (total >= 4096) {
        uint32_t sider = (total + 4095) / 4096;
        hdr = (kimg_alloc_header_t*)vmm_alloker_virtuelle_sider(sider);
        if (hdr) hdr->total_bytes = sider * 4096;
    } else {
        hdr = (kimg_alloc_header_t*)memory_manager_allocate(total);
        if (hdr) hdr->total_bytes = total;
    }

    if (!hdr) return NULL;
    hdr->magic = KIMG_ALLOC_MAGIC;
    return (void*)(hdr + 1);
}

static void kimg_free(void* ptr) {
    if (!ptr) return;
    kimg_alloc_header_t* hdr = ((kimg_alloc_header_t*)ptr) - 1;
    if (hdr->magic != KIMG_ALLOC_MAGIC) return;

    uint32_t total = hdr->total_bytes;
    hdr->magic = 0;

    if (total >= 4096) {
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)hdr, (uint64_t)(total / 4096));
    } else {
        memory_manager_free(hdr);
    }
}

static image_type_t map_libimg_format(libimg_format_t fmt) {
    switch (fmt) {
        case LIBIMG_FMT_JPG: return IMG_TYPE_JPG;
        case LIBIMG_FMT_BMP: return IMG_TYPE_BMP;
        case LIBIMG_FMT_PNG: return IMG_TYPE_PNG;
        default:             return IMG_TYPE_UNKNOWN;
    }
}

void image_manager_init(void) {
    /* Forhåndslaster LIBIMG.ELF slik at den er klar i lib_loader-cachen */
    (void)lib_loader_hent_bibliotek("libimg", sizeof(libimg_interface_t));
}

decoded_image_t* image_load_from_buffer(const uint8_t* file_buffer, uint32_t length) {
    if (!file_buffer || length == 0) return NULL;

    libimg_interface_t* libimg = (libimg_interface_t*)lib_loader_hent_bibliotek("libimg", sizeof(libimg_interface_t));
    if (!libimg || !libimg->decode_auto || !libimg->free_image) return NULL;

    libimg_allocator_t alloc = {
        .alloc = kimg_alloc,
        .free  = kimg_free
    };

    libimg_image_t* raw = libimg->decode_auto(file_buffer, length, &alloc);
    if (!raw) return NULL;

    decoded_image_t* out = (decoded_image_t*)memory_manager_allocate(sizeof(decoded_image_t));
    if (!out) {
        libimg->free_image(raw, &alloc);
        return NULL;
    }

    out->width           = raw->width;
    out->height          = raw->height;
    out->type            = map_libimg_format(raw->format);
    out->rgba_pixel_data = raw->pixels;
    out->allocated_bytes = raw->width * raw->height * sizeof(uint32_t);

    /* Frigjør kun selve libimg_image_t-strukturen; pikslene eies nå av decoded_image_t */
    kimg_free(raw);
    return out;
}

decoded_image_t* image_load_from_file(const char* filepath) {
    if (!filepath || filepath[0] == '\0') return NULL;

    uint32_t pages = 0;
    uint8_t* file_buf = disk_read_program_pages(filepath, &pages);
    if (!file_buf) return NULL;

    decoded_image_t* img = image_load_from_buffer(file_buf, pages * 4096);
    vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)file_buf, (uint64_t)pages);
    return img;
}

void draw_image(int32_t x, int32_t y, const decoded_image_t* img) {
    if (!img || !img->rgba_pixel_data) return;

    for (uint32_t py = 0; py < img->height; py++) {
        for (uint32_t px = 0; px < img->width; px++) {
            uint32_t farge = img->rgba_pixel_data[(py * img->width) + px];
            if ((farge & 0xFF000000) != 0x00000000) {
                sys_draw_pixel(x + (int32_t)px, y + (int32_t)py, farge & 0x00FFFFFF);
            }
        }
    }
}

void image_free(decoded_image_t* img) {
    if (!img) return;
    if (img->rgba_pixel_data) {
        kimg_free(img->rgba_pixel_data);
    }
    memory_manager_free(img);
}
