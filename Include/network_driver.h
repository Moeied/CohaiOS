/* =======================================================================
 * FILE: Include/network_driver.h
 * DESCRIPTION: Agnostisk maskinvarekontrakt for nettverkskort (NIC).
 * ======================================================================= */
#ifndef NETWORK_DRIVER_H
#define NETWORK_DRIVER_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    const char* name;
    uint8_t     mac_address[6];
    bool        (*send_packet)(const uint8_t* data, uint16_t length);
    bool        (*is_link_up)(void);
} network_driver_t;

void network_driver_register(const network_driver_t* driver);
void network_driver_on_packet_received(const uint8_t* data, uint16_t length);

#endif /* NETWORK_DRIVER_H */
