/* Include/video_driver.h */
#ifndef VIDEO_DRIVER_H
#define VIDEO_DRIVER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* 👑 MASKINVARE-STRUKTUREN FLYTTET HIT FOR AGNOSTISK REGISTRERING */
typedef struct __attribute__((packed)) {
    uint16_t width;
    uint16_t height;
    uint32_t addr;   /* Linear Framebuffer-adresse */
    uint16_t mode;   /* Modusnummer */
} vbe_info_t;

typedef struct {
    const char* driver_name;
    uint32_t    width;
    uint32_t    height;
    uint32_t    bpp;
    uint32_t*   framebuffer_physical_addr;

    void (*set_pixel)(uint32_t x, uint32_t y, uint32_t color);
    void (*clear_screen)(uint32_t color);
    void (*flush_backbuffer)(const uint32_t* backbuffer_ptr);
} video_driver_t;

void video_driver_register(video_driver_t* driver);
video_driver_t* video_driver_get_active(void);

#endif /* VIDEO_DRIVER_H */
