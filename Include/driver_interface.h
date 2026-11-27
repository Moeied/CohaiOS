#ifndef DRIVER_INTERFACE_H
#define DRIVER_INTERFACE_H

#include <stdint.h>

/* Den universelle strukturen som definerer en disk-driver (Block Device) */

typedef struct {
    const char *driver_name;
    int (*read_sector)(uint8_t drive_id, uint32_t lba, uint8_t *buffer);
    int (*write_sector)(uint8_t drive_id, uint32_t lba, const uint8_t *buffer);
    uint32_t total_sectors;
} block_device_t;


#endif
