/* =======================================================================
 * FILE: Kernel/Graphics/resource_loader.c
 * DESCRIPTION: Laster WindowResource (.res) og tegner skalerte PNG/ICO-ikoner
 *              med ekte alfa-blending mot underliggende bakgrunnsfarge.
 * ======================================================================= */
#include "resource.h"
#include "image_decoder.h"
#include "memory_manager.h"
#include "draw.h"
#include <stddef.h>

extern uint8_t* disk_read_program_pages(const char* filename, uint32_t* out_pages);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);

static uint32_t alpha_blend_pixel(uint32_t src_argb, uint32_t dst_rgb) {
    uint32_t a = (src_argb >> 24) & 0xFFU;
    if (a == 0xFFU) return src_argb & 0x00FFFFFFU;
    if (a == 0x00U) return dst_rgb & 0x00FFFFFFU;

    uint32_t inv_a = 255U - a;
    uint32_t sr = (src_argb >> 16) & 0xFFU;
    uint32_t sg = (src_argb >> 8)  & 0xFFU;
    uint32_t sb =  src_argb        & 0xFFU;

    uint32_t dr = (dst_rgb >> 16) & 0xFFU;
    uint32_t dg = (dst_rgb >> 8)  & 0xFFU;
    uint32_t db =  dst_rgb        & 0xFFU;

    uint32_t r = ((sr * a) + (dr * inv_a)) / 255U;
    uint32_t g = ((sg * a) + (dg * inv_a)) / 255U;
    uint32_t b = ((sb * a) + (db * inv_a)) / 255U;

    return (r << 16) | (g << 8) | b;
}

void resource_draw_icon_scaled(const decoded_image_t* img,
                               uint32_t dst_x, uint32_t dst_y,
                               uint32_t dst_w, uint32_t dst_h) {
    if (!img || !img->rgba_pixel_data || img->width == 0U || img->height == 0U || dst_w == 0U || dst_h == 0U) {
        return;
    }

    for (uint32_t dy = 0; dy < dst_h; dy++) {
        uint32_t sy = (dy * img->height) / dst_h;
        for (uint32_t dx = 0; dx < dst_w; dx++) {
            uint32_t sx = (dx * img->width) / dst_w;
            uint32_t px = img->rgba_pixel_data[(sy * img->width) + sx];
            uint32_t a  = (px >> 24) & 0xFFU;
            if (a == 0U) continue;

            uint32_t out_rgb = (a == 255U) ? (px & 0x00FFFFFFU) : alpha_blend_pixel(px, 0x00212121U);
            draw_rect(dst_x + dx, dst_y + dy, 1U, 1U, out_rgb);
        }
    }
}

WindowResource* resource_create_from_icon_path(const char* icon_path) {
    if (!icon_path || *icon_path == '\0') return NULL;

    WindowResource* res = (WindowResource*)memory_manager_allocate(sizeof(WindowResource));
    if (!res) return NULL;

    uint8_t* z = (uint8_t*)res;
    for (uint32_t i = 0; i < sizeof(WindowResource); i++) z[i] = 0;

    res->icon = image_load_from_file(icon_path);
    return res;
}

WindowResource* resource_load_from_file(const char* res_path) {
    if (!res_path || *res_path == '\0') return NULL;

    uint32_t pages = 0;
    uint8_t* buf = disk_read_program_pages(res_path, &pages);
    if (!buf || pages == 0) return NULL;

    uint32_t total_bytes = pages * 4096U;
    if (total_bytes < sizeof(CohaiResHeader)) {
        vmm_frigjor_sammenhengende_sider((uint32_t)(uintptr_t)buf, pages);
        return NULL;
    }

    const CohaiResHeader* hdr = (const CohaiResHeader*)buf;
    if (hdr->magic != COHAI_RES_MAGIC || hdr->version != COHAI_RES_VERSION) {
        vmm_frigjor_sammenhengende_sider((uint32_t)(uintptr_t)buf, pages);
        return NULL;
    }

    WindowResource* res = (WindowResource*)memory_manager_allocate(sizeof(WindowResource));
    if (!res) {
        vmm_frigjor_sammenhengende_sider((uint32_t)(uintptr_t)buf, pages);
        return NULL;
    }

    uint8_t* z = (uint8_t*)res;
    for (uint32_t i = 0; i < sizeof(WindowResource); i++) z[i] = 0;

    res->titlebar_color = hdr->titlebar_color;
    res->bg_color       = hdr->bg_color;

    /* 1. Last ikon (enten via sti eller innebygde bytes i .res) */
    if (hdr->icon_size > 0U && (hdr->icon_offset + hdr->icon_size) <= total_bytes) {
        const uint8_t* icon_data = buf + hdr->icon_offset;
        if (hdr->icon_mode == RES_ICON_PATH) {
            char path_buf[128];
            uint32_t copy_len = (hdr->icon_size < 127U) ? hdr->icon_size : 127U;
            for (uint32_t i = 0; i < copy_len; i++) path_buf[i] = (char)icon_data[i];
            path_buf[copy_len] = '\0';
            res->icon = image_load_from_file(path_buf);
        } else if (hdr->icon_mode == RES_ICON_EMBEDDED) {
            res->icon = image_load_from_buffer(icon_data, hdr->icon_size);
        }
    }

    /* 2. Last fontnavn/sti hvis oppgitt */
    if (hdr->font_size > 0U && (hdr->font_offset + hdr->font_size) <= total_bytes) {
        const char* fdata = (const char*)(buf + hdr->font_offset);
        uint32_t flen = (hdr->font_size < 63U) ? hdr->font_size : 63U;
        for (uint32_t i = 0; i < flen; i++) res->font_name[i] = fdata[i];
        res->font_name[flen] = '\0';
    }

    vmm_frigjor_sammenhengende_sider((uint32_t)(uintptr_t)buf, pages);
    return res;
}

void resource_free(WindowResource* res) {
    if (!res) return;
    if (res->icon) {
        image_free(res->icon);
        res->icon = NULL;
    }
    memory_manager_free(res);
}

