/* =======================================================================
 * FILE: Kernel/Network/network_manager.h
 * DESCRIPTION: Grensesnitt for CohaiOS nettverksbehandler.
 * ======================================================================= */
#ifndef NETWORK_MANAGER_H
#define NETWORK_MANAGER_H

#include <stdint.h>
#include <stdbool.h>
#include "network_driver.h"

typedef struct {
    bool     has_device;
    bool     link_up;
    bool     dhcp_configured;
    char     driver_name[32];
    uint8_t  mac[6];
    uint32_t ip_addr;
    uint32_t subnet_mask;
    uint32_t gateway_ip;
    uint32_t dns_ip;
    uint32_t tx_packets;
    uint32_t rx_packets;
} net_status_t;

void     network_manager_init(void);
void     network_manager_poll(void);
void     network_driver_register(const network_driver_t* driver);
void     network_driver_on_packet_received(const uint8_t* data, uint16_t length);
bool     network_send_raw(const uint8_t* frame, uint16_t len);

bool     network_dhcp_discover(void);
int32_t  network_ping(uint32_t target_ip, uint32_t timeout_ticks);
void     network_get_status(net_status_t* out_status);

/* Dynamisk HTTP/HTTPS-nedlasting (uten fast størrelsesbegrensning) */
int32_t  network_http_fetch_dynamic(const char* url);
uint8_t* network_http_get_staged(uint32_t* out_len);
void     network_http_clear_staged(void);

/* Bakoverkompatibel fast-buffer wrapper */
int32_t  network_http_get(const char* url, uint8_t* out_buf, uint32_t max_len);

#endif /* NETWORK_MANAGER_H */
