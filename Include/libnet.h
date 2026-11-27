/* =======================================================================
 * FILE: Include/libnet.h
 * DESCRIPTION: Uavhengig TCP/IP-protokollstakk (Ethernet, ARP, IPv4, ICMP,
 *              UDP, DHCP, DNS, TCP) med Allocator-Injection for Ring 0 og Ring 3.
 * ======================================================================= */
#ifndef LIBNET_H
#define LIBNET_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Allokator- og transport-injeksjon */
typedef void* (*libnet_alloc_fn)(uint64_t size);
typedef void  (*libnet_free_fn)(void* ptr);
typedef bool  (*libnet_tx_fn)(const uint8_t* frame, uint16_t length);

typedef struct {
    libnet_alloc_fn alloc;
    libnet_free_fn  free;
    libnet_tx_fn    send_frame;
    uint8_t         mac[6];
} libnet_config_t;

typedef struct {
    uint32_t ip_addr;      /* Host-endian: 10.0.2.15 = 0x0A00020F */
    uint32_t subnet_mask;
    uint32_t gateway_ip;
    uint32_t dns_ip;
    uint32_t dhcp_server_ip;
    uint32_t lease_time;
    bool     configured;
} libnet_ipv4_info_t;

typedef struct {
    /* Livssyklus og transport */
    bool (*init)(const libnet_config_t* cfg);
    void (*process_rx_frame)(const uint8_t* frame, uint16_t length);
    void (*tick)(uint32_t current_ticks);

    /* Konfigurasjon og status */
    void (*set_static_ip)(uint32_t ip, uint32_t mask, uint32_t gw, uint32_t dns);
    void (*get_ipv4_info)(libnet_ipv4_info_t* out_info);

    /* ARP */
    bool (*arp_resolve)(uint32_t ip, uint8_t out_mac[6]);
    void (*arp_send_request)(uint32_t target_ip);

    /* DHCP */
    void (*dhcp_send_discover)(void);

    /* ICMP (Ping) */
    void (*icmp_send_echo_request)(uint32_t dst_ip, uint16_t id, uint16_t seq);
    bool (*icmp_consume_reply)(uint16_t id, uint16_t seq, uint32_t* out_src_ip, uint8_t* out_ttl);

    /* UDP */
    bool (*udp_send)(uint32_t dst_ip, uint16_t src_port, uint16_t dst_port, const uint8_t* payload, uint16_t len);

    /* DNS (UDP port 53) */
    void     (*dns_send_query)(const char* hostname, uint16_t tx_id);
    bool     (*dns_consume_reply)(uint16_t tx_id, uint32_t* out_ip);

    /* TCP-klient (enkel blokkerende/pollet strøm for HTTP) */
    bool     (*tcp_connect_start)(uint32_t dst_ip, uint16_t src_port, uint16_t dst_port);
    int      (*tcp_get_state)(void); /* 0=CLOSED, 1=SYN_SENT, 2=ESTABLISHED, 3=FIN_WAIT */
    bool     (*tcp_send_data)(const uint8_t* data, uint16_t len);
    uint32_t (*tcp_read_data)(uint8_t* out_buf, uint32_t max_len);
    void     (*tcp_close)(void);
} libnet_api_t;

/* Hjelpemakroer for IP-konvertering (host-endian) */
#define LIBNET_IP(a, b, c, d) \
(((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

/* Standard ELF-inngangspunkt for lib_loader */
bool libnet_hent_api(void* api_ptr);

#endif /* LIBNET_H */
