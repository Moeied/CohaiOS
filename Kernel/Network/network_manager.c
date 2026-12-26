/* =======================================================================
 * FILE: Kernel/Network/network_manager.c (DEL 1/5)
 * DESCRIPTION: Agnostisk nettverksbehandler som kobler NIC-drivere til
 *              LIBNET.ELF (/LibSys/LIBNET.ELF) og kjernens systemkall.
 *              Inkluderer dynamisk ekspanderende HTTP/HTTPS-mottaksbuffer.
 * ======================================================================= */
#include "network_manager.h"
#include "network_driver.h"
#include "memory_manager.h"
#include "libnet.h"
#include "libtls.h"
#include <stddef.h>

extern void*             lib_loader_hent_bibliotek(const char* bib_navn, uint32_t api_struct_size);
extern volatile uint64_t system_ticks;
static uint64_t nm_get_ticks(void) { return system_ticks; }

static const network_driver_t* active_nic = NULL;
static const libnet_api_t*     net_api    = NULL;
static const libtls_api_t*     tls_api    = NULL;

static uint32_t tx_count = 0;
static uint32_t rx_count = 0;

/* Enkel ringkø for innkommende pakker fra IRQ-kontekst */
#define RX_QUEUE_SLOTS 64
#define RX_MAX_FRAME   1536

/* Dynamisk lenket 4 KiB-chunk-kjede (0 store sammenhengende kjerneallokeringer) */
#define HTTP_CHUNK_BYTES 4096U

typedef struct http_chunk_node {
    struct http_chunk_node* next;
    uint32_t                used;
    uint8_t                 data[HTTP_CHUNK_BYTES];
} http_chunk_t;

typedef struct {
    uint8_t  data[RX_MAX_FRAME];
    uint16_t length;
    bool     ready;
} rx_slot_t;

static volatile rx_slot_t rx_queue[RX_QUEUE_SLOTS];
static volatile uint32_t  rx_head = 0;
static volatile uint32_t  rx_tail = 0;

/* Dynamisk chunk-kjede for ubegrenset HTTP/HTTPS-mottak */
static http_chunk_t* staged_head      = NULL;
static http_chunk_t* staged_tail      = NULL;
static uint32_t      staged_total_len = 0;

static void net_strcpy_safe(char* dst, const char* src, uint32_t max_len) {
    uint32_t i = 0;
    if (!dst || max_len == 0) return;
    if (src) {
        while (src[i] != '\0' && i + 1 < max_len) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

bool network_send_raw(const uint8_t* frame, uint16_t len) {
    if (!active_nic || !active_nic->send_packet || !frame || len == 0) return false;
    bool ok = active_nic->send_packet(frame, len);
    if (ok) tx_count++;
    return ok;
}

void network_driver_register(const network_driver_t* driver) {
    if (!driver) return;
    active_nic = driver;

    if (net_api && net_api->init) {
        libnet_config_t cfg;
        cfg.alloc      = memory_manager_allocate;
        cfg.free       = memory_manager_free;
        cfg.send_frame = network_send_raw;
        for (int i = 0; i < 6; i++) cfg.mac[i] = driver->mac_address[i];

        net_api->init(&cfg);
        /* Start DHCP automatisk slik at IP er klar ved oppstart */
        net_api->dhcp_send_discover();
    }
}

/* =======================================================================
 * FILE: Kernel/Network/network_manager.c (DEL 2/5)
 * DESCRIPTION: IRQ-pakkekø, polling, DHCP, ICMP Ping og statusrapportering.
 * ======================================================================= */
void network_driver_on_packet_received(const uint8_t* data, uint16_t length) {
    if (!data || length == 0 || length > RX_MAX_FRAME) return;
    rx_count++;

    uint32_t next = (rx_head + 1U) % RX_QUEUE_SLOTS;
    if (next == rx_tail) return; /* Kø full */

        volatile rx_slot_t* slot = &rx_queue[rx_head];
    for (uint16_t i = 0; i < length; i++) {
        slot->data[i] = *(data + i);
    }
    slot->length = length;
    slot->ready  = true;
    rx_head = next;
}

extern void rtl8139_poll(void);

void network_manager_poll(void) {
    rtl8139_poll();
    if (!net_api || !net_api->process_rx_frame) return;

    while (rx_tail != rx_head) {
        volatile rx_slot_t* slot = &rx_queue[rx_tail];
        if (slot->ready) {
            net_api->process_rx_frame((const uint8_t*)slot->data, slot->length);
            slot->ready = false;
        }
        rx_tail = (rx_tail + 1U) % RX_QUEUE_SLOTS;
    }
}

bool network_dhcp_discover(void) {
    if (!active_nic || !net_api) return false;
    net_api->dhcp_send_discover();

    uint64_t start = system_ticks;
    while ((system_ticks - start) < 300ULL) { /* Maks 3 sek ved 100 Hz PIT */
        network_manager_poll();
        libnet_ipv4_info_t info;
        net_api->get_ipv4_info(&info);
        if (info.configured) return true;
        asm volatile ("hlt");
    }
    return false;
}

int32_t network_ping(uint32_t target_ip, uint32_t timeout_ticks) {
    if (!active_nic || !net_api) return -1;
    if (timeout_ticks == 0) timeout_ticks = 200U;

    static uint16_t ping_seq = 1;
    uint16_t seq = ping_seq++;
    uint16_t id  = 0x434FU;

    /* Sørg for at ARP-oppslag er gjort før vi måler RTT */
    uint8_t dummy_mac[6];
    if (!net_api->arp_resolve(target_ip, dummy_mac)) {
        net_api->icmp_send_echo_request(target_ip, id, seq); /* Trigger ARP */
        uint64_t arp_start = system_ticks;
        while ((system_ticks - arp_start) < 100ULL) {
            network_manager_poll();
            if (net_api->arp_resolve(target_ip, dummy_mac)) break;
            asm volatile ("hlt");
        }
    }

    uint64_t start = system_ticks;
    net_api->icmp_send_echo_request(target_ip, id, seq);

    while ((system_ticks - start) < (uint64_t)timeout_ticks) {
        network_manager_poll();
        uint32_t src_ip = 0;
        uint8_t  ttl    = 0;
        if (net_api->icmp_consume_reply(id, seq, &src_ip, &ttl)) {
            uint64_t elapsed = system_ticks - start;
            return (int32_t)(elapsed * 10ULL); /* Returner millisekunder (100 Hz = 10 ms/tick) */
        }
        asm volatile ("hlt");
    }
    return -1;
}

void network_get_status(net_status_t* out_status) {
    if (!out_status) return;
    for (uint32_t i = 0; i < sizeof(net_status_t); i++) {
        *((uint8_t*)out_status + i) = 0;
    }

    network_manager_poll();

    if (!active_nic) return;
    out_status->has_device = true;
    out_status->link_up    = active_nic->is_link_up ? active_nic->is_link_up() : true;
    out_status->tx_packets = tx_count;
    out_status->rx_packets = rx_count;
    net_strcpy_safe(out_status->driver_name, active_nic->name, sizeof(out_status->driver_name));
    for (int i = 0; i < 6; i++) out_status->mac[i] = active_nic->mac_address[i];

    if (net_api && net_api->get_ipv4_info) {
        libnet_ipv4_info_t info;
        net_api->get_ipv4_info(&info);
        out_status->dhcp_configured = info.configured;
        out_status->ip_addr         = info.ip_addr;
        out_status->subnet_mask     = info.subnet_mask;
        out_status->gateway_ip      = info.gateway_ip;
        out_status->dns_ip          = info.dns_ip;
    }
}

/* =======================================================================
 * FILE: Kernel/Network/network_manager.c (DEL 3/5)
 * DESCRIPTION: IPv4/URL-parsing og dynamisk minnevekst for HTTP/HTTPS.
 * ======================================================================= */
static uint32_t net_parse_ipv4_literal(const char* str) {
    if (!str) return 0;
    uint32_t parts[4] = {0, 0, 0, 0};
    int part_idx = 0;
    bool has_digit = false;

    for (int i = 0; str[i] != '\0'; i++) {
        char c = str[i];
        if (c >= '0' && c <= '9') {
            has_digit = true;
            parts[part_idx] = parts[part_idx] * 10U + (uint32_t)(c - '0');
            if (parts[part_idx] > 255U) return 0;
        } else if (c == '.') {
            if (!has_digit || part_idx >= 3) return 0;
            part_idx++;
            has_digit = false;
        } else {
            return 0;
        }
    }
    if (part_idx != 3 || !has_digit) return 0;
    return (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
}

static void net_parse_http_url(const char* url, bool* out_is_https,
                               char* out_host, uint32_t host_max,
                               uint16_t* out_port, char* out_path, uint32_t path_max) {
    const char* p = url;
    bool is_https = false;

    if (p[0]=='h' && p[1]=='t' && p[2]=='t' && p[3]=='p' && p[4]=='s' &&
        p[5]==':' && p[6]=='/' && p[7]=='/') {
        is_https = true;
    p += 8;
        } else if (p[0]=='h' && p[1]=='t' && p[2]=='t' && p[3]=='p' &&
            p[4]==':' && p[5]=='/' && p[6]=='/') {
            p += 7;
            }

            if (out_is_https) *out_is_https = is_https;

            uint32_t h = 0;
    while (*p != '\0' && *p != ':' && *p != '/' && h + 1 < host_max) {
        out_host[h++] = *p++;
    }
    out_host[h] = '\0';

    uint16_t port = is_https ? 443U : 80U;
    if (*p == ':') {
        p++;
        uint32_t parsed_p = 0;
        while (*p >= '0' && *p <= '9') {
            parsed_p = parsed_p * 10U + (uint32_t)(*p - '0');
            p++;
        }
        if (parsed_p > 0 && parsed_p <= 65535U) port = (uint16_t)parsed_p;
    }
    *out_port = port;

    if (*p == '/') {
        net_strcpy_safe(out_path, p, path_max);
    } else {
        out_path[0] = '/';
        out_path[1] = '\0';
    }
                               }

static bool net_staged_append(const uint8_t* src, uint32_t len) {
    uint32_t off = 0;
    while (off < len) {
        if (staged_tail == NULL || staged_tail->used >= HTTP_CHUNK_BYTES) {
            http_chunk_t* node = (http_chunk_t*)memory_manager_allocate(sizeof(http_chunk_t));
            if (!node) return false;
            node->next = NULL;
            node->used = 0;
            if (staged_tail) staged_tail->next = node;
            else staged_head = node;
            staged_tail = node;
        }
        uint32_t space = HTTP_CHUNK_BYTES - staged_tail->used;
        uint32_t take  = ((len - off) < space) ? (len - off) : space;
        for (uint32_t i = 0; i < take; i++) {
            staged_tail->data[staged_tail->used + i] = src[off + i];
        }
        staged_tail->used += take;
        staged_total_len  += take;
        off += take;
    }
    return true;
}

void network_http_clear_staged(void) {
    http_chunk_t* cur = staged_head;
    while (cur != NULL) {
        http_chunk_t* nxt = cur->next;
        memory_manager_free(cur);
        cur = nxt;
    }
    staged_head      = NULL;
    staged_tail      = NULL;
    staged_total_len = 0;
}

uint32_t network_http_get_staged_len(void) {
    return staged_total_len;
}

uint32_t network_http_copy_staged_range(uint32_t offset, uint8_t* dst, uint32_t len) {
    if (!dst || len == 0 || offset >= staged_total_len) return 0;
    http_chunk_t* cur = staged_head;
    uint32_t pos = 0;
    while (cur != NULL && (pos + cur->used) <= offset) {
        pos += cur->used;
        cur = cur->next;
    }
    uint32_t copied = 0;
    while (cur != NULL && copied < len) {
        uint32_t in_chunk_off = (offset + copied) - pos;
        uint32_t avail = cur->used - in_chunk_off;
        uint32_t take  = ((len - copied) < avail) ? (len - copied) : avail;
        for (uint32_t i = 0; i < take; i++) {
            dst[copied + i] = cur->data[in_chunk_off + i];
        }
        copied += take;
        pos += cur->used;
        cur = cur->next;
    }
    return copied;
}

uint8_t* network_http_get_staged(uint32_t* out_len) {
    if (out_len) *out_len = staged_total_len;
    return staged_head ? staged_head->data : NULL;
}

/* =======================================================================
 * FILE: Kernel/Network/network_manager.c (DEL 4/5)
 * DESCRIPTION: Dynamisk HTTP/HTTPS-nedlasting (del 1: oppslag og handshake).
 * ======================================================================= */
int32_t network_http_fetch_dynamic(const char* url) {
    network_http_clear_staged();

    if (!active_nic || !net_api || !url) return -2;

    libnet_ipv4_info_t info;
    net_api->get_ipv4_info(&info);
    if (!info.configured) {
        if (!network_dhcp_discover()) return -3;
        net_api->get_ipv4_info(&info);
    }

    char host[128];
    char path[256];
    uint16_t port = 80;
    bool is_https = false;
    net_parse_http_url(url, &is_https, host, sizeof(host), &port, path, sizeof(path));
    if (host[0] == '\0') return -11;
    if (is_https && !tls_api) return -12;

    /* 1. Finn mål-IP (direkte IPv4 eller DNS-oppslag) */
    uint32_t target_ip = net_parse_ipv4_literal(host);
    if (target_ip == 0) {
        static uint16_t dns_tx = 0x2001U;
        uint16_t tx_id = dns_tx++;

        uint32_t dns_srv = info.dns_ip ? info.dns_ip : LIBNET_IP(10, 0, 2, 3);
        uint8_t dummy_mac[6];
        if (!net_api->arp_resolve(dns_srv, dummy_mac)) {
            net_api->arp_send_request(dns_srv);
            uint64_t a_start = system_ticks;
            while ((system_ticks - a_start) < 100ULL) {
                network_manager_poll();
                if (net_api->arp_resolve(dns_srv, dummy_mac)) break;
                asm volatile ("hlt");
            }
        }

        net_api->dns_send_query(host, tx_id);
        uint64_t d_start = system_ticks;
        while ((system_ticks - d_start) < 300ULL) {
            network_manager_poll();
            if (net_api->dns_consume_reply(tx_id, &target_ip)) break;
            asm volatile ("hlt");
        }
        if (target_ip == 0) return -10;
    }

    /* 2. Sikre ARP for mål-IP eller gateway */
    uint8_t mac[6];
    if (!net_api->arp_resolve(target_ip, mac)) {
        uint32_t hop = target_ip;
        if (info.subnet_mask != 0 && info.gateway_ip != 0 &&
            (target_ip & info.subnet_mask) != (info.ip_addr & info.subnet_mask)) {
            hop = info.gateway_ip;
            }
            net_api->arp_send_request(hop);
        uint64_t a_start = system_ticks;
        while ((system_ticks - a_start) < 100ULL) {
            network_manager_poll();
            if (net_api->arp_resolve(target_ip, mac)) break;
            asm volatile ("hlt");
        }
    }

    /* 3. Start TCP-tilkobling (3-veis håndtrykk) */
    static uint16_t ephemeral_port = 49152U;
    uint16_t src_port = ephemeral_port++;
    if (ephemeral_port < 49152U) ephemeral_port = 49152U;

    if (!net_api->tcp_connect_start(target_ip, src_port, port)) return -20;

    uint64_t c_start = system_ticks;
    while ((system_ticks - c_start) < 300ULL) {
        network_manager_poll();
        int st = net_api->tcp_get_state();
        if (st == 2) break;       /* TCP_STATE_ESTABLISHED */
            if (st == 0) return -21;   /* RST / Avvist */
                asm volatile ("hlt");
    }
    if (net_api->tcp_get_state() != 2) {
        net_api->tcp_close();
        return -22;
    }

    /* 3b. Utfør TLS handshake hvis HTTPS */
    int32_t tls_read_err = 0;
    if (is_https) {
        libtls_config_t tcfg;
        tcfg.alloc    = memory_manager_allocate;
        tcfg.free     = memory_manager_free;
        tcfg.tcp_send = net_api->tcp_send_data;
        tcfg.tcp_recv = net_api->tcp_read_data;
        tcfg.net_poll     = network_manager_poll;
        tcfg.get_ticks    = nm_get_ticks;
        tcfg.tcp_state    = net_api->tcp_get_state;
        tcfg.entropy_seed = (uint32_t)system_ticks;

        if (!tls_api->init(&tcfg)) {
            net_api->tcp_close();
            return -30;
        }
        if (!tls_api->connect(host)) {
            int32_t terr = tls_api->get_state ? tls_api->get_state() : -31;
            tls_api->close();
            net_api->tcp_close();
            return (terr < 0) ? terr : -31;
        }
    }

    /* 4. Bygg og send HTTP/1.0 GET-forespørsel */
    char req[512];
    uint32_t pos = 0;
    const char* s1 = "GET ";
    const char* s2 = " HTTP/1.1\r\nHost: ";
    const char* s3 = "\r\nUser-Agent: CohaiOS-Vev/1.0\r\nAccept: text/html,*/*\r\nAccept-Encoding: identity\r\nConnection: close\r\n\r\n";

    for (int i = 0; s1[i] && pos + 1 < sizeof(req); i++) req[pos++] = s1[i];
    for (int i = 0; path[i] && pos + 1 < sizeof(req); i++) req[pos++] = path[i];
    for (int i = 0; s2[i] && pos + 1 < sizeof(req); i++) req[pos++] = s2[i];
    for (int i = 0; host[i] && pos + 1 < sizeof(req); i++) req[pos++] = host[i];
    for (int i = 0; s3[i] && pos + 1 < sizeof(req); i++) req[pos++] = s3[i];
    req[pos] = '\0';

    uint8_t io_scratch[2048];
    uint32_t total_rx = 0;

    if (is_https) {
        if (tls_api->write((const uint8_t*)req, pos) < 0) {
            tls_api->close();
            net_api->tcp_close();
            return -40;
        }

        uint64_t r_start      = system_ticks;
        uint64_t last_rx_tick = system_ticks;

        while (total_rx < (2048U * 1024U) && (system_ticks - r_start) < 800ULL) {
            network_manager_poll();
            int32_t n = tls_api->read(io_scratch, sizeof(io_scratch));
            if (n < 0) { tls_read_err = n; break; }
            if (n > 0) {
                if (!net_staged_append(io_scratch, (uint32_t)n)) break;
                total_rx += (uint32_t)n;
                last_rx_tick = system_ticks;
                continue;
            }
            if (net_api->tcp_get_state() == 0) {
                int32_t tail = tls_api->read(io_scratch, sizeof(io_scratch));
                if (tail > 0) {
                    net_staged_append(io_scratch, (uint32_t)tail);
                    total_rx += (uint32_t)tail;
                }
                break;
            }
            if (total_rx > 0 && (system_ticks - last_rx_tick) > 150ULL) break;
            asm volatile ("hlt");
        }

        tls_api->close();
        net_api->tcp_close();
    } else {
        net_api->tcp_send_data((const uint8_t*)req, (uint16_t)pos);

        uint64_t r_start      = system_ticks;
        uint64_t last_rx_tick = system_ticks;

        while ((system_ticks - r_start) < 800ULL) {
            network_manager_poll();

            while (true) {
                uint32_t n = net_api->tcp_read_data(io_scratch, sizeof(io_scratch));
                if (n == 0) break;
                if (!net_staged_append(io_scratch, n)) {
                    net_api->tcp_close();
                    network_http_clear_staged();
                    return -1;
                }
                total_rx += n;
                last_rx_tick = system_ticks;
            }

            if (net_api->tcp_get_state() == 0) break;
            if (total_rx > 0 && (system_ticks - last_rx_tick) > 150ULL) break;
            asm volatile ("hlt");
        }

        net_api->tcp_close();
    }

    if (total_rx == 0U) {
        network_http_clear_staged();
        if (is_https && tls_read_err < 0) return tls_read_err;
        return is_https ? -41 : -42;
    }
    return (int32_t)total_rx;
}

/* Bakoverkompatibel wrapper dersom eldre kode kaller network_http_get direkte */
int32_t network_http_get(const char* url, uint8_t* out_buf, uint32_t max_len) {
    if (!out_buf || max_len < 2) return -1;
    int32_t total = network_http_fetch_dynamic(url);
    if (total < 0) return -1;

    uint32_t copy_len = (uint32_t)total;
    if (copy_len > max_len - 1U) copy_len = max_len - 1U;
    copy_len = network_http_copy_staged_range(0, out_buf, copy_len);
    out_buf[copy_len] = '\0';
    network_http_clear_staged();
    return (int32_t)copy_len;
}

void network_manager_init(void) {
    for (uint32_t i = 0; i < RX_QUEUE_SLOTS; i++) {
        rx_queue[i].ready = false;
    }

    net_api = (const libnet_api_t*)lib_loader_hent_bibliotek("LIBNET", sizeof(libnet_api_t));
    tls_api = (const libtls_api_t*)lib_loader_hent_bibliotek("LIBTLS", sizeof(libtls_api_t));
}
