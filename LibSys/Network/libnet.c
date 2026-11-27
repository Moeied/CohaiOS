/* =======================================================================
 * FILE: LibSys/Network/libnet.c (DEL 1/4: Konstanter, strukturer og tilstand)
 * DESCRIPTION: Selvstendig nettverksstakk (Ethernet II, ARP, IPv4, ICMP,
 *              UDP og full 4-veis DHCP-klient). Kompilert til LIBNET.ELF.
 * ======================================================================= */
#include "libnet.h"

/* Ethernet-konstanter */
#define ETH_HEADER_LEN          14U
#define ETH_MIN_FRAME_LEN       60U
#define ETH_MAC_LEN             6U
#define ETH_TYPE_IPV4           0x0800U
#define ETH_TYPE_ARP            0x0806U

/* ARP-konstanter */
#define ARP_HTYPE_ETH           1U
#define ARP_PTYPE_IPV4          0x0800U
#define ARP_IPV4_PLEN           4U
#define ARP_OP_REQUEST          1U
#define ARP_OP_REPLY            2U
#define ARP_CACHE_SIZE          16

/* IPv4-konstanter */
#define IPV4_VER_IHL_DEFAULT    0x45U
#define IPV4_MIN_HEADER_LEN     20U
#define IPV4_DEFAULT_TTL        64U
#define IPV4_ADDR_BROADCAST     0xFFFFFFFFU
#define IPV4_DEFAULT_NETMASK    0xFFFFFF00U
#define IP_PROTO_ICMP           1U
#define IP_PROTO_UDP            17U

/* ICMP-konstanter */
#define ICMP_ECHO_REPLY         0U
#define ICMP_ECHO_REQUEST       8U
#define ICMP_PING_PAYLOAD       "CohaiOS-Ping-Payload-2026"
#define ICMP_PING_PAYLOAD_LEN   (sizeof(ICMP_PING_PAYLOAD) - 1U)

/* DHCP-konstanter */
#define DHCP_CLIENT_PORT        68U
#define DHCP_SERVER_PORT        67U
#define DHCP_MAGIC_COOKIE       0x63825363U
#define DHCP_INITIAL_XID        0x434F4841U /* "COHA" */
#define DHCP_PKT_BUF_SIZE       300U

#define DHCP_OP_BOOTREQUEST     1U
#define DHCP_OP_BOOTREPLY       2U
#define DHCP_HTYPE_ETHERNET     1U
#define DHCP_FLAG_BROADCAST     0x8000U

#define DHCP_DISCOVER           1U
#define DHCP_OFFER              2U
#define DHCP_REQUEST            3U
#define DHCP_ACK                5U

#define DHCP_OPT_PAD            0U
#define DHCP_OPT_SUBNET_MASK    1U
#define DHCP_OPT_ROUTER         3U
#define DHCP_OPT_DNS_SERVER     6U
#define DHCP_OPT_REQUESTED_IP   50U
#define DHCP_OPT_MSG_TYPE       53U
#define DHCP_OPT_SERVER_ID      54U
#define DHCP_OPT_PARAM_LIST     55U
#define DHCP_OPT_END            255U

typedef struct {
    uint8_t  dst_mac[ETH_MAC_LEN];
    uint8_t  src_mac[ETH_MAC_LEN];
    uint16_t ethertype;
} __attribute__((packed)) eth_hdr_t;

typedef struct {
    uint16_t htype;
    uint16_t ptype;
    uint8_t  hlen;
    uint8_t  plen;
    uint16_t oper;
    uint8_t  sha[ETH_MAC_LEN];
    uint32_t spa;
    uint8_t  tha[ETH_MAC_LEN];
    uint32_t tpa;
} __attribute__((packed)) arp_pkt_t;

typedef struct {
    uint8_t  ver_ihl;
    uint8_t  tos;
    uint16_t total_len;
    uint16_t id;
    uint16_t frag_off;
    uint8_t  ttl;
    uint8_t  protocol;
    uint16_t checksum;
    uint32_t src_ip;
    uint32_t dst_ip;
} __attribute__((packed)) ipv4_hdr_t;

typedef struct {
    uint8_t  type;
    uint8_t  code;
    uint16_t checksum;
    uint16_t id;
    uint16_t seq;
} __attribute__((packed)) icmp_hdr_t;

typedef struct {
    uint16_t src_port;
    uint16_t dst_port;
    uint16_t length;
    uint16_t checksum;
} __attribute__((packed)) udp_hdr_t;

typedef struct {
    uint8_t  op;
    uint8_t  htype;
    uint8_t  hlen;
    uint8_t  hops;
    uint32_t xid;
    uint16_t secs;
    uint16_t flags;
    uint32_t ciaddr;
    uint32_t yiaddr;
    uint32_t siaddr;
    uint32_t giaddr;
    uint8_t  chaddr[16];
    uint8_t  sname[64];
    uint8_t  file[128];
    uint32_t magic;
} __attribute__((packed)) dhcp_hdr_t;

typedef struct {
    uint32_t ip;
    uint8_t  mac[ETH_MAC_LEN];
    bool     valid;
} arp_entry_t;

/* Intern tilstand */
static libnet_config_t    net_cfg;
static libnet_ipv4_info_t ip_info;
static arp_entry_t        arp_cache[ARP_CACHE_SIZE];
static uint16_t           ip_id_counter = 1;
static uint32_t           dhcp_xid      = DHCP_INITIAL_XID;

/* Siste mottatte ICMP Echo Reply */
static volatile bool      icmp_reply_ready = false;
static uint16_t           icmp_reply_id    = 0;
static uint16_t           icmp_reply_seq   = 0;
static uint32_t           icmp_reply_src   = 0;
static uint8_t            icmp_reply_ttl   = 0;

/* =======================================================================
 * FILE: LibSys/Network/libnet.c (DEL 2/4: Hjelpefunksjoner og ARP-protokoll)
 * ======================================================================= */

static inline uint16_t htons(uint16_t v) {
    return (uint16_t)((v << 8) | (v >> 8));
}

static inline uint16_t ntohs(uint16_t v) {
    return htons(v);
}

static inline uint32_t htonl(uint32_t v) {
    return ((v & 0x000000FFU) << 24) |
           ((v & 0x0000FF00U) << 8)  |
           ((v & 0x00FF0000U) >> 8)  |
           ((v & 0xFF000000U) >> 24);
}

static inline uint32_t ntohl(uint32_t v) {
    return htonl(v);
}

static void net_memcpy(void* dst, const void* src, uint32_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = 0; i < n; i++) *(d + i) = *(s + i);
}

static void net_memset(void* dst, uint8_t val, uint32_t n) {
    uint8_t* d = (uint8_t*)dst;
    for (uint32_t i = 0; i < n; i++) *(d + i) = val;
}

static uint16_t net_checksum(const void* data, uint32_t len) {
    const uint8_t* p = (const uint8_t*)data;
    uint32_t sum = 0;
    for (uint32_t i = 0; (i + 1U) < len; i += 2U) {
        sum += ((uint32_t)(*(p + i)) << 8) | (uint32_t)(*(p + i + 1U));
    }
    if (len & 1U) {
        sum += (uint32_t)(*(p + len - 1U)) << 8;
    }
    while (sum >> 16) {
        sum = (sum & 0xFFFFU) + (sum >> 16);
    }
    return htons((uint16_t)(~sum));
}

/* --- ARP Cache --- */
static void arp_cache_update(uint32_t ip, const uint8_t* mac) {
    if (ip == 0 || ip == IPV4_ADDR_BROADCAST) return;
    int free_idx = -1;
    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].valid && arp_cache[i].ip == ip) {
            net_memcpy(arp_cache[i].mac, mac, ETH_MAC_LEN);
            return;
        }
        if (!arp_cache[i].valid && free_idx < 0) {
            free_idx = i;
        }
    }
    int idx = (free_idx >= 0) ? free_idx : 0;
    arp_cache[idx].ip = ip;
    net_memcpy(arp_cache[idx].mac, mac, ETH_MAC_LEN);
    arp_cache[idx].valid = true;
}

static bool net_arp_resolve(uint32_t ip, uint8_t* out_mac) {
    if (ip == IPV4_ADDR_BROADCAST) {
        net_memset(out_mac, 0xFF, ETH_MAC_LEN);
        return true;
    }
    uint32_t next_hop = ip;
    if (ip_info.configured && ip_info.subnet_mask != 0 && ip_info.gateway_ip != 0) {
        if ((ip & ip_info.subnet_mask) != (ip_info.ip_addr & ip_info.subnet_mask)) {
            next_hop = ip_info.gateway_ip;
        }
    }

    for (int i = 0; i < ARP_CACHE_SIZE; i++) {
        if (arp_cache[i].valid && arp_cache[i].ip == next_hop) {
            net_memcpy(out_mac, arp_cache[i].mac, ETH_MAC_LEN);
            return true;
        }
    }
    return false;
}

static void net_arp_send_request(uint32_t target_ip) {
    if (!net_cfg.send_frame) return;

    uint8_t frame[ETH_MIN_FRAME_LEN];
    net_memset(frame, 0, sizeof(frame));

    eth_hdr_t* eth = (eth_hdr_t*)frame;
    net_memset(eth->dst_mac, 0xFF, ETH_MAC_LEN);
    net_memcpy(eth->src_mac, net_cfg.mac, ETH_MAC_LEN);
    eth->ethertype = htons(ETH_TYPE_ARP);

    arp_pkt_t* arp = (arp_pkt_t*)(frame + ETH_HEADER_LEN);
    arp->htype = htons(ARP_HTYPE_ETH);
    arp->ptype = htons(ARP_PTYPE_IPV4);
    arp->hlen  = ETH_MAC_LEN;
    arp->plen  = ARP_IPV4_PLEN;
    arp->oper  = htons(ARP_OP_REQUEST);
    net_memcpy(arp->sha, net_cfg.mac, ETH_MAC_LEN);
    arp->spa   = htonl(ip_info.ip_addr);
    net_memset(arp->tha, 0x00, ETH_MAC_LEN);
    arp->tpa   = htonl(target_ip);

    net_cfg.send_frame(frame, ETH_MIN_FRAME_LEN);
}

static void arp_send_reply(const uint8_t* dst_mac, uint32_t dst_ip) {
    if (!net_cfg.send_frame || !ip_info.configured) return;

    uint8_t frame[ETH_MIN_FRAME_LEN];
    net_memset(frame, 0, sizeof(frame));

    eth_hdr_t* eth = (eth_hdr_t*)frame;
    net_memcpy(eth->dst_mac, dst_mac, ETH_MAC_LEN);
    net_memcpy(eth->src_mac, net_cfg.mac, ETH_MAC_LEN);
    eth->ethertype = htons(ETH_TYPE_ARP);

    arp_pkt_t* arp = (arp_pkt_t*)(frame + ETH_HEADER_LEN);
    arp->htype = htons(ARP_HTYPE_ETH);
    arp->ptype = htons(ARP_PTYPE_IPV4);
    arp->hlen  = ETH_MAC_LEN;
    arp->plen  = ARP_IPV4_PLEN;
    arp->oper  = htons(ARP_OP_REPLY);
    net_memcpy(arp->sha, net_cfg.mac, ETH_MAC_LEN);
    arp->spa   = htonl(ip_info.ip_addr);
    net_memcpy(arp->tha, dst_mac, ETH_MAC_LEN);
    arp->tpa   = htonl(dst_ip);

    net_cfg.send_frame(frame, ETH_MIN_FRAME_LEN);
}

/* =======================================================================
 * FILE: LibSys/Network/libnet.c (DEL 3/4: IPv4-, UDP-, DHCP- og ICMP-utsendelse)
 * ======================================================================= */

static bool ipv4_send_packet(uint32_t dst_ip, uint8_t proto, const uint8_t* payload, uint16_t payload_len) {
    if (!net_cfg.send_frame || !net_cfg.alloc || !net_cfg.free) return false;

    uint8_t dst_mac[ETH_MAC_LEN];
    if (dst_ip == IPV4_ADDR_BROADCAST) {
        net_memset(dst_mac, 0xFF, ETH_MAC_LEN);
    } else if (!net_arp_resolve(dst_ip, dst_mac)) {
        uint32_t hop = dst_ip;
        if (ip_info.configured && ip_info.subnet_mask != 0 && ip_info.gateway_ip != 0) {
            if ((dst_ip & ip_info.subnet_mask) != (ip_info.ip_addr & ip_info.subnet_mask)) {
                hop = ip_info.gateway_ip;
            }
        }
        net_arp_send_request(hop);
        return false;
    }

    uint16_t ip_total = (uint16_t)(sizeof(ipv4_hdr_t) + payload_len);
    uint16_t frame_len = (uint16_t)(ETH_HEADER_LEN + ip_total);
    if (frame_len < ETH_MIN_FRAME_LEN) frame_len = ETH_MIN_FRAME_LEN;

    uint8_t* frame = (uint8_t*)net_cfg.alloc(frame_len);
    if (!frame) return false;
    net_memset(frame, 0, frame_len);

    eth_hdr_t* eth = (eth_hdr_t*)frame;
    net_memcpy(eth->dst_mac, dst_mac, ETH_MAC_LEN);
    net_memcpy(eth->src_mac, net_cfg.mac, ETH_MAC_LEN);
    eth->ethertype = htons(ETH_TYPE_IPV4);

    ipv4_hdr_t* ip = (ipv4_hdr_t*)(frame + ETH_HEADER_LEN);
    ip->ver_ihl   = IPV4_VER_IHL_DEFAULT;
    ip->tos       = 0;
    ip->total_len = htons(ip_total);
    ip->id        = htons(ip_id_counter++);
    ip->frag_off  = 0;
    ip->ttl       = IPV4_DEFAULT_TTL;
    ip->protocol  = proto;
    ip->checksum  = 0;
    ip->src_ip    = htonl(ip_info.ip_addr);
    ip->dst_ip    = htonl(dst_ip);
    ip->checksum  = net_checksum(ip, sizeof(ipv4_hdr_t));

    if (payload && payload_len > 0) {
        net_memcpy(frame + ETH_HEADER_LEN + sizeof(ipv4_hdr_t), payload, payload_len);
    }

    bool ok = net_cfg.send_frame(frame, frame_len);
    net_cfg.free(frame);
    return ok;
}

static bool net_udp_send(uint32_t dst_ip, uint16_t src_port, uint16_t dst_port, const uint8_t* payload, uint16_t len) {
    if (!net_cfg.alloc || !net_cfg.free) return false;

    uint16_t udp_len = (uint16_t)(sizeof(udp_hdr_t) + len);
    uint8_t* buf = (uint8_t*)net_cfg.alloc(udp_len);
    if (!buf) return false;

    udp_hdr_t* udp = (udp_hdr_t*)buf;
    udp->src_port = htons(src_port);
    udp->dst_port = htons(dst_port);
    udp->length   = htons(udp_len);
    udp->checksum = 0;

    if (payload && len > 0) {
        net_memcpy(buf + sizeof(udp_hdr_t), payload, len);
    }

    bool ok = ipv4_send_packet(dst_ip, IP_PROTO_UDP, buf, udp_len);
    net_cfg.free(buf);
    return ok;
}

#include "libnet_dns.c"
#include "libnet_tcp.c"

static void dhcp_send_message(uint8_t msg_type, uint32_t requested_ip, uint32_t server_ip) {
    uint8_t pkt[DHCP_PKT_BUF_SIZE];
    net_memset(pkt, 0, sizeof(pkt));

    dhcp_hdr_t* dhcp = (dhcp_hdr_t*)pkt;
    dhcp->op    = DHCP_OP_BOOTREQUEST;
    dhcp->htype = DHCP_HTYPE_ETHERNET;
    dhcp->hlen  = ETH_MAC_LEN;
    dhcp->xid   = htonl(dhcp_xid);
    dhcp->flags = htons(DHCP_FLAG_BROADCAST);
    net_memcpy(dhcp->chaddr, net_cfg.mac, ETH_MAC_LEN);
    dhcp->magic = htonl(DHCP_MAGIC_COOKIE);

    uint32_t idx = sizeof(dhcp_hdr_t);
    pkt[idx++] = DHCP_OPT_MSG_TYPE; pkt[idx++] = 1; pkt[idx++] = msg_type;

    if (msg_type == DHCP_REQUEST && requested_ip != 0) {
        uint32_t req_be = htonl(requested_ip);
        pkt[idx++] = DHCP_OPT_REQUESTED_IP; pkt[idx++] = 4;
        net_memcpy(pkt + idx, &req_be, 4); idx += 4;

        if (server_ip != 0) {
            uint32_t srv_be = htonl(server_ip);
            pkt[idx++] = DHCP_OPT_SERVER_ID; pkt[idx++] = 4;
            net_memcpy(pkt + idx, &srv_be, 4); idx += 4;
        }
    }

    pkt[idx++] = DHCP_OPT_PARAM_LIST; pkt[idx++] = 3;
    pkt[idx++] = DHCP_OPT_SUBNET_MASK;
    pkt[idx++] = DHCP_OPT_ROUTER;
    pkt[idx++] = DHCP_OPT_DNS_SERVER;

    pkt[idx++] = DHCP_OPT_END;

    net_udp_send(IPV4_ADDR_BROADCAST, DHCP_CLIENT_PORT, DHCP_SERVER_PORT, pkt, (uint16_t)idx);
}

static void net_dhcp_send_discover(void) {
    dhcp_xid++;
    ip_info.configured = false;
    ip_info.ip_addr    = 0;
    dhcp_send_message(DHCP_DISCOVER, 0, 0);
}

static void dhcp_handle_packet(const uint8_t* data, uint16_t len) {
    if (len < sizeof(dhcp_hdr_t)) return;
    const dhcp_hdr_t* dhcp = (const dhcp_hdr_t*)data;
    if (dhcp->op != DHCP_OP_BOOTREPLY || ntohl(dhcp->xid) != dhcp_xid) return;
    if (ntohl(dhcp->magic) != DHCP_MAGIC_COOKIE) return;

    uint32_t offered_ip = ntohl(dhcp->yiaddr);
    uint8_t  msg_type   = 0;
    uint32_t mask       = IPV4_DEFAULT_NETMASK;
    uint32_t gw         = 0;
    uint32_t dns        = 0;
    uint32_t srv_id     = ntohl(dhcp->siaddr);

    uint32_t pos = sizeof(dhcp_hdr_t);
    while (pos < len) {
        uint8_t opt = data[pos++];
        if (opt == DHCP_OPT_PAD) continue;
        if (opt == DHCP_OPT_END) break;
        if (pos >= len) break;
        uint8_t opt_len = data[pos++];
        if (pos + opt_len > len) break;

        if (opt == DHCP_OPT_MSG_TYPE && opt_len >= 1) {
            msg_type = data[pos];
        } else if (opt == DHCP_OPT_SUBNET_MASK && opt_len >= 4) {
            uint32_t v; net_memcpy(&v, data + pos, 4); mask = ntohl(v);
        } else if (opt == DHCP_OPT_ROUTER && opt_len >= 4) {
            uint32_t v; net_memcpy(&v, data + pos, 4); gw = ntohl(v);
        } else if (opt == DHCP_OPT_DNS_SERVER && opt_len >= 4) {
            uint32_t v; net_memcpy(&v, data + pos, 4); dns = ntohl(v);
        } else if (opt == DHCP_OPT_SERVER_ID && opt_len >= 4) {
            uint32_t v; net_memcpy(&v, data + pos, 4); srv_id = ntohl(v);
        }
        pos += opt_len;
    }

    if (msg_type == DHCP_OFFER && offered_ip != 0) {
        dhcp_send_message(DHCP_REQUEST, offered_ip, srv_id);
    } else if (msg_type == DHCP_ACK && offered_ip != 0) {
        ip_info.ip_addr        = offered_ip;
        ip_info.subnet_mask    = mask;
        ip_info.gateway_ip     = gw;
        ip_info.dns_ip         = dns;
        ip_info.dhcp_server_ip = srv_id;
        ip_info.configured     = true;

        if (gw != 0) {
            net_arp_send_request(gw);
        }
    }
}

static void net_icmp_send_echo_request(uint32_t dst_ip, uint16_t id, uint16_t seq) {
    uint8_t pkt[sizeof(icmp_hdr_t) + ICMP_PING_PAYLOAD_LEN];
    net_memset(pkt, 0, sizeof(pkt));

    icmp_hdr_t* icmp = (icmp_hdr_t*)pkt;
    icmp->type     = ICMP_ECHO_REQUEST;
    icmp->code     = 0;
    icmp->id       = htons(id);
    icmp->seq      = htons(seq);
    icmp->checksum = 0;

    const char* tag = ICMP_PING_PAYLOAD;
    for (uint32_t i = 0; i != ICMP_PING_PAYLOAD_LEN; i++) {
        pkt[sizeof(icmp_hdr_t) + i] = (uint8_t)tag[i];
    }

    icmp->checksum = net_checksum(pkt, sizeof(pkt));
    icmp_reply_ready = false;
    ipv4_send_packet(dst_ip, IP_PROTO_ICMP, pkt, sizeof(pkt));
}

static bool net_icmp_consume_reply(uint16_t id, uint16_t seq, uint32_t* out_src_ip, uint8_t* out_ttl) {
    if (!icmp_reply_ready) return false;
    if (icmp_reply_id != id || icmp_reply_seq != seq) return false;

    icmp_reply_ready = false;
    if (out_src_ip) *out_src_ip = icmp_reply_src;
    if (out_ttl)    *out_ttl    = icmp_reply_ttl;
    return true;
}

/* =======================================================================
 * FILE: LibSys/Network/libnet.c (DEL 4/4: Innkommende rammebehandling og API-eksport)
 * ======================================================================= */

static void net_process_rx_frame(const uint8_t* frame, uint16_t length) {
    if (!frame || length < ETH_HEADER_LEN) return;

    const eth_hdr_t* eth = (const eth_hdr_t*)frame;
    uint16_t etype = ntohs(eth->ethertype);
    const uint8_t* payload = frame + ETH_HEADER_LEN;
    uint16_t plen = (uint16_t)(length - ETH_HEADER_LEN);

    if (etype == ETH_TYPE_ARP) {
        if (plen < sizeof(arp_pkt_t)) return;
        const arp_pkt_t* arp = (const arp_pkt_t*)payload;
        if (ntohs(arp->htype) != ARP_HTYPE_ETH || ntohs(arp->ptype) != ARP_PTYPE_IPV4) return;

        uint32_t sender_ip = ntohl(arp->spa);
        uint32_t target_ip = ntohl(arp->tpa);
        arp_cache_update(sender_ip, arp->sha);

        if (ntohs(arp->oper) == ARP_OP_REQUEST && ip_info.configured && target_ip == ip_info.ip_addr) {
            arp_send_reply(arp->sha, sender_ip);
        }
    } else if (etype == ETH_TYPE_IPV4) {
        if (plen < sizeof(ipv4_hdr_t)) return;
        const ipv4_hdr_t* ip = (const ipv4_hdr_t*)payload;
        uint8_t ihl = (uint8_t)((ip->ver_ihl & 0x0FU) * 4U);
        if (ihl < IPV4_MIN_HEADER_LEN || plen < ihl) return;

        arp_cache_update(ntohl(ip->src_ip), eth->src_mac);

        uint16_t total_len = ntohs(ip->total_len);
        if (total_len > plen) total_len = plen;
        if (total_len <= ihl) return;

        const uint8_t* l4 = payload + ihl;
        uint16_t l4_len = (uint16_t)(total_len - ihl);

        if (ip->protocol == IP_PROTO_ICMP && l4_len >= sizeof(icmp_hdr_t)) {
            const icmp_hdr_t* icmp = (const icmp_hdr_t*)l4;
            if (icmp->type == ICMP_ECHO_REQUEST && ip_info.configured && ntohl(ip->dst_ip) == ip_info.ip_addr) {
                uint8_t* reply = (uint8_t*)net_cfg.alloc(l4_len);
                if (reply) {
                    net_memcpy(reply, l4, l4_len);
                    icmp_hdr_t* r_hdr = (icmp_hdr_t*)reply;
                    r_hdr->type     = ICMP_ECHO_REPLY;
                    r_hdr->checksum = 0;
                    r_hdr->checksum = net_checksum(reply, l4_len);
                    ipv4_send_packet(ntohl(ip->src_ip), IP_PROTO_ICMP, reply, l4_len);
                    net_cfg.free(reply);
                }
            } else if (icmp->type == ICMP_ECHO_REPLY) {
                icmp_reply_id    = ntohs(icmp->id);
                icmp_reply_seq   = ntohs(icmp->seq);
                icmp_reply_src   = ntohl(ip->src_ip);
                icmp_reply_ttl   = ip->ttl;
                icmp_reply_ready = true;
            }
        } else if (ip->protocol == IP_PROTO_UDP && l4_len >= sizeof(udp_hdr_t)) {
            const udp_hdr_t* udp = (const udp_hdr_t*)l4;
            uint16_t dport = ntohs(udp->dst_port);
            if (dport == DHCP_CLIENT_PORT && l4_len > sizeof(udp_hdr_t)) {
                dhcp_handle_packet(l4 + sizeof(udp_hdr_t), (uint16_t)(l4_len - sizeof(udp_hdr_t)));
            } else if (dport == DNS_CLIENT_PORT && l4_len > sizeof(udp_hdr_t)) {
                dns_handle_packet(l4 + sizeof(udp_hdr_t), (uint16_t)(l4_len - sizeof(udp_hdr_t)));
            }
        } else if (ip->protocol == IP_PROTO_TCP && l4_len >= sizeof(tcp_hdr_t)) {
            tcp_handle_packet(ntohl(ip->src_ip), l4, l4_len);
        }
    }
}

static bool net_init(const libnet_config_t* cfg) {
    if (!cfg || !cfg->alloc || !cfg->free || !cfg->send_frame) return false;
    net_cfg = *cfg;
    net_memset(&ip_info, 0, sizeof(ip_info));
    net_memset(arp_cache, 0, sizeof(arp_cache));
    return true;
}

static void net_tick(uint32_t current_ticks) {
    (void)current_ticks;
}

static void net_set_static_ip(uint32_t ip, uint32_t mask, uint32_t gw, uint32_t dns) {
    ip_info.ip_addr     = ip;
    ip_info.subnet_mask = mask;
    ip_info.gateway_ip  = gw;
    ip_info.dns_ip      = dns;
    ip_info.configured  = true;
}

static void net_get_ipv4_info(libnet_ipv4_info_t* out_info) {
    if (out_info) *out_info = ip_info;
}

static libnet_api_t libnet_api;

bool libnet_hent_api(void* api_ptr) {
    if (!api_ptr) return false;
    libnet_api_t* api = (libnet_api_t*)api_ptr;

    api->init                   = net_init;
    api->process_rx_frame       = net_process_rx_frame;
    api->tick                   = net_tick;
    api->set_static_ip          = net_set_static_ip;
    api->get_ipv4_info          = net_get_ipv4_info;
    api->arp_resolve            = net_arp_resolve;
    api->arp_send_request       = net_arp_send_request;
    api->dhcp_send_discover     = net_dhcp_send_discover;
    api->icmp_send_echo_request = net_icmp_send_echo_request;
    api->icmp_consume_reply     = net_icmp_consume_reply;
    api->udp_send               = net_udp_send;
    api->dns_send_query         = net_dns_send_query;
    api->dns_consume_reply      = net_dns_consume_reply;
    api->tcp_connect_start      = net_tcp_connect_start;
    api->tcp_get_state          = net_tcp_get_state;
    api->tcp_send_data          = net_tcp_send_data;
    api->tcp_read_data          = net_tcp_read_data;
    api->tcp_close              = net_tcp_close;

    return true;
}


