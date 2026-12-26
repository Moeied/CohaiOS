/* =======================================================================
 * FILE: LibSys/Network/libnet_tcp.c
 * DESCRIPTION: Kompakt TCP-klient for HTTP/TLS i LIBNET.ELF.
 * ======================================================================= */

#define IP_PROTO_TCP            6U

#define TCP_FLAG_FIN            0x01U
#define TCP_FLAG_SYN            0x02U
#define TCP_FLAG_RST            0x04U
#define TCP_FLAG_PSH            0x08U
#define TCP_FLAG_ACK            0x10U

#define TCP_STATE_CLOSED        0
#define TCP_STATE_SYN_SENT      1
#define TCP_STATE_ESTABLISHED   2
#define TCP_STATE_FIN_WAIT      3

#define TCP_RX_BUF_SIZE         131072U
#define TCP_WINDOW_SIZE         32768U
#define TCP_INITIAL_SEQ         0x10203040U
#define TCP_SEQ_STEP            0x1000U

typedef struct {
    uint16_t src_port;
    uint16_t dst_port;
    uint32_t seq_num;
    uint32_t ack_num;
    uint8_t  data_off;
    uint8_t  flags;
    uint16_t window;
    uint16_t checksum;
    uint16_t urgent_ptr;
} __attribute__((packed)) tcp_hdr_t;

static volatile int tcp_state       = TCP_STATE_CLOSED;
static uint32_t     tcp_peer_ip     = 0;
static uint16_t     tcp_local_p     = 0;
static uint16_t     tcp_remote_p    = 0;
static uint32_t     tcp_seq         = TCP_INITIAL_SEQ;
static uint32_t     tcp_ack         = 0;

static uint8_t*     tcp_rx_buf      = NULL;
static uint32_t     tcp_rx_head     = 0;
static uint32_t     tcp_rx_tail     = 0;
static uint32_t     tcp_rx_count    = 0;

static uint16_t tcp_checksum(uint32_t src_ip, uint32_t dst_ip, const uint8_t* tcp_seg, uint16_t tcp_len) {
    uint32_t sum = 0;
    sum += (src_ip >> 16) & 0xFFFFU;
    sum += src_ip & 0xFFFFU;
    sum += (dst_ip >> 16) & 0xFFFFU;
    sum += dst_ip & 0xFFFFU;
    sum += IP_PROTO_TCP;
    sum += tcp_len;

    for (uint16_t i = 0; (i + 1U) < tcp_len; i += 2U) {
        sum += ((uint32_t)tcp_seg[i] << 8) | (uint32_t)tcp_seg[i + 1];
    }
    if (tcp_len & 1U) {
        sum += (uint32_t)tcp_seg[tcp_len - 1] << 8;
    }
    while (sum >> 16) {
        sum = (sum & 0xFFFFU) + (sum >> 16);
    }
    return htons((uint16_t)(~sum));
}

static bool tcp_send_segment(uint8_t flags, const uint8_t* data, uint16_t data_len) {
    if (!net_cfg.alloc || !net_cfg.free) return false;

    uint16_t opt_len = (flags & TCP_FLAG_SYN) ? 4U : 0U;
    uint16_t hdr_len = (uint16_t)(sizeof(tcp_hdr_t) + opt_len);
    uint16_t total   = (uint16_t)(hdr_len + data_len);
    uint8_t* seg = (uint8_t*)net_cfg.alloc(total);
    if (!seg) return false;
    net_memset(seg, 0, total);

    tcp_hdr_t* tcp = (tcp_hdr_t*)seg;
    tcp->src_port = htons(tcp_local_p);
    tcp->dst_port = htons(tcp_remote_p);
    tcp->seq_num  = htonl(tcp_seq);
    tcp->ack_num  = htonl(tcp_ack);
    tcp->data_off = (uint8_t)((hdr_len / 4U) << 4);
    tcp->flags    = flags;
    uint32_t free_win = (TCP_RX_BUF_SIZE > tcp_rx_count) ? (TCP_RX_BUF_SIZE - tcp_rx_count) : 0U;
    if (free_win > 4380U) free_win = 4380U;
    tcp->window   = htons((uint16_t)free_win);
    tcp->checksum = 0;

    if (flags & TCP_FLAG_SYN) {
        seg[sizeof(tcp_hdr_t) + 0] = 2U;
        seg[sizeof(tcp_hdr_t) + 1] = 4U;
        seg[sizeof(tcp_hdr_t) + 2] = 0x05U;
        seg[sizeof(tcp_hdr_t) + 3] = 0xB4U;
    }

    if (data && data_len > 0) {
        net_memcpy(seg + hdr_len, data, data_len);
    }

    tcp->checksum = tcp_checksum(ip_info.ip_addr, tcp_peer_ip, seg, total);
    bool ok = ipv4_send_packet(tcp_peer_ip, IP_PROTO_TCP, seg, total);
    net_cfg.free(seg);

    if (ok) {
        if (flags & TCP_FLAG_SYN) tcp_seq += 1U;
        if (flags & TCP_FLAG_FIN) tcp_seq += 1U;
        tcp_seq += data_len;
    }
    return ok;
}

static bool net_tcp_connect_start(uint32_t dst_ip, uint16_t src_port, uint16_t dst_port) {
    if (!ip_info.configured || !net_cfg.alloc) return false;

    if (tcp_rx_buf == NULL) {
        tcp_rx_buf = (uint8_t*)net_cfg.alloc(TCP_RX_BUF_SIZE);
        if (!tcp_rx_buf) return false;
    }
    tcp_rx_head     = 0;
    tcp_rx_tail     = 0;
    tcp_rx_count    = 0;
    tcp_peer_ip     = dst_ip;
    tcp_local_p     = src_port;
    tcp_remote_p    = dst_port;
    tcp_seq        += TCP_SEQ_STEP;
    tcp_ack         = 0;
    tcp_state       = TCP_STATE_SYN_SENT;

    return tcp_send_segment(TCP_FLAG_SYN, NULL, 0);
}

static int net_tcp_get_state(void) {
    return tcp_state;
}

static bool net_tcp_send_data(const uint8_t* data, uint16_t len) {
    if (tcp_state != TCP_STATE_ESTABLISHED || !data || len == 0) return false;
    return tcp_send_segment(TCP_FLAG_PSH | TCP_FLAG_ACK, data, len);
}

static uint32_t net_tcp_read_data(uint8_t* out_buf, uint32_t max_len) {
    if (!tcp_rx_buf || tcp_rx_count == 0U || !out_buf || max_len == 0U) return 0;
    uint32_t to_copy = (tcp_rx_count < max_len) ? tcp_rx_count : max_len;
    for (uint32_t i = 0; i < to_copy; i++) {
        out_buf[i] = tcp_rx_buf[tcp_rx_tail];
        tcp_rx_tail = (tcp_rx_tail + 1U) % TCP_RX_BUF_SIZE;
    }
    tcp_rx_count -= to_copy;
    return to_copy;
}

static void net_tcp_close(void) {
    if (tcp_state == TCP_STATE_ESTABLISHED) {
        tcp_send_segment(TCP_FLAG_FIN | TCP_FLAG_ACK, NULL, 0);
    }
    tcp_state = TCP_STATE_CLOSED;
}

static void tcp_handle_packet(uint32_t src_ip, const uint8_t* data, uint16_t len) {
    if (len < sizeof(tcp_hdr_t) || src_ip != tcp_peer_ip) return;
    const tcp_hdr_t* tcp = (const tcp_hdr_t*)data;

    if (ntohs(tcp->dst_port) != tcp_local_p || ntohs(tcp->src_port) != tcp_remote_p) return;

    uint8_t hdr_bytes = (uint8_t)(((tcp->data_off >> 4) & 0x0FU) * 4U);
    if (hdr_bytes < sizeof(tcp_hdr_t) || hdr_bytes > len) return;

    uint32_t seg_seq = ntohl(tcp->seq_num);
    uint8_t  flags   = tcp->flags;
    const uint8_t* payload = data + hdr_bytes;
    uint16_t payload_len   = (uint16_t)(len - hdr_bytes);

    if (flags & TCP_FLAG_RST) {
        tcp_state = TCP_STATE_CLOSED;
        return;
    }

    if (tcp_state == TCP_STATE_SYN_SENT) {
        if ((flags & (TCP_FLAG_SYN | TCP_FLAG_ACK)) == (TCP_FLAG_SYN | TCP_FLAG_ACK)) {
            tcp_ack   = seg_seq + 1U;
            tcp_state = TCP_STATE_ESTABLISHED;
            tcp_send_segment(TCP_FLAG_ACK, NULL, 0);
        }
        return;
    }

    if (tcp_state == TCP_STATE_ESTABLISHED || tcp_state == TCP_STATE_FIN_WAIT) {
        if (payload_len > 0) {
            uint32_t free_space = TCP_RX_BUF_SIZE - tcp_rx_count;
            if (seg_seq == tcp_ack && tcp_rx_buf != NULL && payload_len <= free_space) {
                for (uint32_t i = 0; i < payload_len; i++) {
                    tcp_rx_buf[tcp_rx_head] = payload[i];
                    tcp_rx_head = (tcp_rx_head + 1U) % TCP_RX_BUF_SIZE;
                }
                tcp_rx_count += payload_len;
                tcp_ack += payload_len;
                tcp_send_segment(TCP_FLAG_ACK, NULL, 0);
            } else {
                tcp_send_segment(TCP_FLAG_ACK, NULL, 0);
            }
        }

        if ((flags & TCP_FLAG_FIN) && seg_seq == tcp_ack) {
            tcp_ack += 1U;
            tcp_send_segment(TCP_FLAG_ACK, NULL, 0);
            tcp_state = TCP_STATE_CLOSED;
        }
    }
}

