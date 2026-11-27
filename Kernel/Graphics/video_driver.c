/* =======================================================================
 * COHAI-OS VIDEO DRIVER REGISTRY
 * Fil: Kernel/Graphics/video_driver.c
 * ======================================================================= */
#include "video_driver.h"
#include <stddef.h>

static video_driver_t* aktiv_video_driver = NULL;

void video_driver_register(video_driver_t* driver) {
    if (driver != NULL) {
        aktiv_video_driver = driver;
    }
}

video_driver_t* video_driver_get_active(void) {
    return aktiv_video_driver;
}
