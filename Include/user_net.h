#ifndef USER_NET_H
#define USER_NET_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    bool     has_device;
    bool     link_up;
    bool     dhcp_configured;
    char     driver_name[16 + 16];
    uint8_t  mac[6];
    uint32_t ip_addr;
    uint32_t subnet_mask;
    uint32_t gateway_ip;
    uint32_t dns_ip;
    uint32_t tx_packets;
    uint32_t rx_packets;
} unet_status_t;

bool    unet_get_status(unet_status_t* out_status);
bool    unet_dhcp_renew(void);
int32_t unet_ping(uint32_t target_ip, uint32_t timeout_ticks);

/* Dynamisk 2-stegs HTTP/HTTPS API (vokser og krymper etter sidens faktiske størrelse) */
int32_t unet_http_fetch(const char* url);
int32_t unet_http_read_staged(uint8_t* out_buf, uint32_t buf_cap);

/* Bakoverkompatibel fast-buffer funksjon */
int32_t unet_http_get(const char* url, uint8_t* out_buf, uint32_t max_len);

#endif /* USER_NET_H */
