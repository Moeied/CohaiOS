/* =======================================================================
 * FILE: LibSys/Network/libnet_dns.c
 * DESCRIPTION: DNS-klient (UDP port 53, A-record oppslag) for LIBNET.ELF.
 * ======================================================================= */

#define DNS_SERVER_PORT         53U
#define DNS_CLIENT_PORT         53053U
#define DNS_FALLBACK_SERVER_IP  LIBNET_IP(10, 0, 2, 3)

#define DNS_PKT_BUF_SIZE        256U
#define DNS_MAX_NAME_POS        230U
#define DNS_MAX_LABEL_POS       235U

#define DNS_FLAG_QR             0x8000U
#define DNS_FLAG_RD             0x0100U
#define DNS_PTR_MASK            0xC0U

#define DNS_TYPE_A              1U
#define DNS_CLASS_IN            1U
#define DNS_IPV4_ADDR_LEN       4U

typedef struct {
    uint16_t id;
    uint16_t flags;
    uint16_t qdcount;
    uint16_t ancount;
    uint16_t nscount;
    uint16_t arcount;
} __attribute__((packed)) dns_hdr_t;

static volatile bool dns_reply_ready = false;
static uint16_t      dns_reply_id    = 0;
static uint32_t      dns_reply_ip    = 0;

static void net_dns_send_query(const char* hostname, uint16_t tx_id) {
    if (!hostname || *hostname == '\0') return;

    uint32_t dns_srv = ip_info.dns_ip;
    if (dns_srv == 0) dns_srv = DNS_FALLBACK_SERVER_IP;

    uint8_t pkt[DNS_PKT_BUF_SIZE];
    net_memset(pkt, 0, sizeof(pkt));

    dns_hdr_t* hdr = (dns_hdr_t*)pkt;
    hdr->id      = htons(tx_id);
    hdr->flags   = htons(DNS_FLAG_RD);
    hdr->qdcount = htons(1U);

    uint32_t pos = sizeof(dns_hdr_t);
    const char* p = hostname;
    while (*p != '\0' && pos != DNS_MAX_NAME_POS) {
        uint32_t len_pos = pos++;
        uint8_t label_len = 0;
        while (*p != '\0' && *p != '.' && pos != DNS_MAX_LABEL_POS) {
            pkt[pos++] = (uint8_t)(*p++);
            label_len++;
        }
        pkt[len_pos] = label_len;
        if (*p == '.') p++;
    }
    pkt[pos++] = 0;

    pkt[pos++] = 0; pkt[pos++] = DNS_TYPE_A;
    pkt[pos++] = 0; pkt[pos++] = DNS_CLASS_IN;

    dns_reply_ready = false;
    net_udp_send(dns_srv, DNS_CLIENT_PORT, DNS_SERVER_PORT, pkt, (uint16_t)pos);
}

static uint32_t dns_skip_name(const uint8_t* data, uint32_t len, uint32_t offset) {
    while (offset != len && offset < len) {
        uint8_t b = data[offset];
        if (b == 0) return offset + 1U;
        if ((b & DNS_PTR_MASK) == DNS_PTR_MASK) return offset + 2U;
        offset += (uint32_t)b + 1U;
    }
    return len;
}

static void dns_handle_packet(const uint8_t* data, uint16_t len) {
    if (len < sizeof(dns_hdr_t)) return;
    const dns_hdr_t* hdr = (const dns_hdr_t*)data;

    uint16_t flags = ntohs(hdr->flags);
    if ((flags & DNS_FLAG_QR) == 0) return;

    uint16_t qdcount = ntohs(hdr->qdcount);
    uint16_t ancount = ntohs(hdr->ancount);
    if (ancount == 0) return;

    uint32_t pos = sizeof(dns_hdr_t);
    for (uint16_t q = 0; q != qdcount && pos < len; q++) {
        pos = dns_skip_name(data, len, pos);
        pos += 4U;
    }

    for (uint16_t a = 0; a != ancount && (pos + 12U) <= len; a++) {
        pos = dns_skip_name(data, len, pos);
        if ((pos + 10U) > len) break;

        uint16_t rtype  = (uint16_t)((data[pos] << 8) | data[pos + 1]);
        uint16_t rclass = (uint16_t)((data[pos + 2] << 8) | data[pos + 3]);
        uint16_t rdlen  = (uint16_t)((data[pos + 8] << 8) | data[pos + 9]);
        pos += 10U;

        if (rtype == DNS_TYPE_A && rclass == DNS_CLASS_IN &&
            rdlen == DNS_IPV4_ADDR_LEN && (pos + DNS_IPV4_ADDR_LEN) <= len) {
            dns_reply_id = ntohs(hdr->id);
            dns_reply_ip = ((uint32_t)data[pos] << 24) |
                           ((uint32_t)data[pos + 1] << 16) |
                           ((uint32_t)data[pos + 2] << 8) |
                           (uint32_t)data[pos + 3];
            dns_reply_ready = true;
            return;
        }
        pos += rdlen;
    }
}

static bool net_dns_consume_reply(uint16_t tx_id, uint32_t* out_ip) {
    if (!dns_reply_ready || dns_reply_id != tx_id) return false;
    dns_reply_ready = false;
    if (out_ip) *out_ip = dns_reply_ip;
    return true;
}

