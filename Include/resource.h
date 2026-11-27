/* =======================================================================
 * FILE: Include/resource.h
 * DESCRIPTION: Binær ressurskontrakt (.res) for vinduer og programmer i CohaiOS.
 *              Støtter både filpeker og innebygde PNG/ICO-data, font og tema.
 * ======================================================================= */
#ifndef RESOURCE_H
#define RESOURCE_H

#include <stdint.h>
#include <stdbool.h>

#define COHAI_RES_MAGIC         0x53455243U /* "CRES" */
#define COHAI_RES_VERSION       1U

typedef struct decoded_image_t decoded_image_t;

typedef enum {
    RES_ICON_NONE     = 0,
    RES_ICON_PATH     = 1, /* Data i .res er en null-terminert filsti, f.eks. "/Icons/vev.png" */
    RES_ICON_EMBEDDED = 2  /* Data i .res er rå PNG- eller ICO-bytes direkte */
} ResIconMode;

typedef struct {
    uint32_t magic;               /* COHAI_RES_MAGIC */
    uint16_t version;             /* COHAI_RES_VERSION */
    uint16_t flags;

    /* Ikon (støtter både PNG og ICO, eksternt eller innebygd) */
    uint8_t  icon_mode;           /* ResIconMode */
    uint8_t  reserved[3];
    uint32_t icon_offset;         /* Byte-offset i .res-filen */
    uint32_t icon_size;           /* Lengde i bytes */

    /* Font og fargetema */
    uint32_t font_offset;         /* Byte-offset til fontsti/navn (0 = standard) */
    uint32_t font_size;
    uint32_t titlebar_color;      /* 0 = bruk standard */
    uint32_t bg_color;            /* 0 = bruk standard */
    uint8_t  titlebar_opacity;

    /* Forhåndsdefinerte widgets (for fremtidig utvidelse) */
    uint16_t widget_count;
    uint16_t reserved2;
    uint32_t widget_table_offset;
} __attribute__((packed)) CohaiResHeader;

typedef struct {
    decoded_image_t* icon;
    char             font_name[64];
    uint32_t         titlebar_color;
    uint32_t         bg_color;
    uint8_t  titlebar_opacity; /* 0 = bruk vinduets standard, 1..255 = egendefinert alfa */

} WindowResource;

/* Laster en .res-fil fra disk (eller oppretter en enkel ressurs fra en ikonsti) */
WindowResource* resource_load_from_file(const char* res_path);
WindowResource* resource_create_from_icon_path(const char* icon_path);
void            resource_free(WindowResource* res);

/* Tegner et ikon (PNG/ICO) skalert til (dst_w x dst_h) med full alfa-blending */
void            resource_draw_icon_scaled(const decoded_image_t* img,
                                          uint32_t dst_x, uint32_t dst_y,
                                          uint32_t dst_w, uint32_t dst_h);

#endif /* RESOURCE_H */
