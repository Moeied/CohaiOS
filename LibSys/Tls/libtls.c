/* =======================================================================
 * FILE: LibSys/Tls/libtls.c
 * DESCRIPTION: Offentlig API for TLS 1.3 & TLS 1.2 Engine.
 * ======================================================================= */
#include "tls_internal.h"

tls_context_t g_tls;

static bool libtls_init(const libtls_config_t* cfg) {
    if (!cfg || !cfg->alloc || !cfg->free || !cfg->tcp_send || !cfg->tcp_recv) return false;
    tls_memset(&g_tls, 0, sizeof(g_tls));
    g_tls.cfg = *cfg;
    g_tls.prng_state = TLS_PRNG_SEED_DEFAULT;

    uint32_t tsc_lo = 0, tsc_hi = 0;
    asm volatile ("rdtsc" : "=a"(tsc_lo), "=d"(tsc_hi));
    g_tls.prng_state ^= (tsc_lo ^ tsc_hi ^ (uint32_t)(uintptr_t)cfg);
    if (g_tls.prng_state == 0U) g_tls.prng_state = TLS_PRNG_SEED_DEFAULT;

    g_tls.hs_transcript = (uint8_t*)g_tls.cfg.alloc(TLS_TRANSCRIPT_CAP);
    g_tls.rx_rec_buf    = (uint8_t*)g_tls.cfg.alloc(TLS_RX_BUF_CAP);
    g_tls.rx_plain_buf  = (uint8_t*)g_tls.cfg.alloc(TLS_MAX_RECORD_PAYLOAD);
    if (!g_tls.hs_transcript || !g_tls.rx_rec_buf || !g_tls.rx_plain_buf) return false;

    g_tls.state = TLS_STATE_INIT;
    return true;
}

static bool libtls_connect(const char* hostname) {
    if (!g_tls.hs_transcript || !g_tls.rx_rec_buf || !g_tls.rx_plain_buf) return false;
    g_tls.last_err = 0;
    g_tls.is_tls13 = false;
    g_tls.crypto_tx_active = false;
    g_tls.crypto_rx_active = false;
    g_tls.server_cert_requested = false;
    g_tls.has_server_pub_key = false;
    g_tls.tx_seq_num = 0;
    g_tls.rx_seq_num = 0;
    g_tls.hs_transcript_len = 0;
    g_tls.rx_plain_len = 0;
    g_tls.rx_plain_off = 0;
    g_tls.state = TLS_STATE_INIT;
    g_tls.read_max_spins = TLS_HANDSHAKE_MAX_SPINS;

    if (!tls_send_client_hello(hostname)) {
        g_tls.state = TLS_STATE_ERROR;
        return false;
    }

    uint8_t rec_type = 0;
    uint16_t rec_len = 0;
    if (!tls_recv_record(&rec_type, &rec_len)) {
        g_tls.last_err = -101;
        g_tls.state = TLS_STATE_ERROR;
        return false;
    }
    if (rec_type == TLS_CT_ALERT && rec_len >= 2U) {
        g_tls.last_err = -(200 + (int)g_tls.rx_rec_buf[1]);
        g_tls.state = TLS_STATE_ERROR;
        return false;
    }
    if (rec_type != TLS_CT_HANDSHAKE || rec_len < TLS_HS_HDR_LEN) {
        g_tls.last_err = -(300 + (int)rec_type);
        g_tls.state = TLS_STATE_ERROR;
        return false;
    }

    uint8_t hs_type = g_tls.rx_rec_buf[0];
    uint32_t hs_len = ((uint32_t)g_tls.rx_rec_buf[1] << 16) |
                      ((uint32_t)g_tls.rx_rec_buf[2] << 8)  |
                      ((uint32_t)g_tls.rx_rec_buf[3]);
    if (hs_type != TLS_HS_SERVER_HELLO || (TLS_HS_HDR_LEN + hs_len) > rec_len) {
        g_tls.last_err = -403;
        g_tls.state = TLS_STATE_ERROR;
        return false;
    }

    transcript_append(g_tls.rx_rec_buf, TLS_HS_HDR_LEN + hs_len);
    if (!tls_parse_server_hello(g_tls.rx_rec_buf + TLS_HS_HDR_LEN, hs_len)) {
        g_tls.last_err = -401;
        g_tls.state = TLS_STATE_ERROR;
        return false;
    }

    bool ok = g_tls.is_tls13
        ? tls13_complete_handshake()
        : tls12_complete_handshake(TLS_HS_HDR_LEN + hs_len, rec_len);
    if (!ok) {
        if (g_tls.last_err == 0) g_tls.last_err = -402;
        g_tls.state = TLS_STATE_ERROR;
    }
    return ok;
}

static int32_t libtls_write(const uint8_t* data, uint32_t len) {
    if (g_tls.state != TLS_STATE_ESTABLISHED || !data) return -1;
    uint32_t sent = 0;
    while (sent < len) {
        uint32_t chunk = len - sent;
        if (chunk > TLS_MAX_RECORD_PAYLOAD) chunk = TLS_MAX_RECORD_PAYLOAD;
        if (!tls_send_record(TLS_CT_APPLICATION_DATA, data + sent, (uint16_t)chunk)) {
            g_tls.state = TLS_STATE_ERROR;
            return -1;
        }
        sent += chunk;
    }
    return (int32_t)sent;
}

static int32_t libtls_read(uint8_t* buffer, uint32_t max_len) {
    if (g_tls.state != TLS_STATE_ESTABLISHED || !buffer || max_len == 0U) return -1;
    if (g_tls.rx_plain_off < g_tls.rx_plain_len) {
        uint32_t avail = g_tls.rx_plain_len - g_tls.rx_plain_off;
        uint32_t to_copy = (max_len < avail) ? max_len : avail;
        tls_memcpy(buffer, g_tls.rx_plain_buf + g_tls.rx_plain_off, to_copy);
        g_tls.rx_plain_off += to_copy;
        return (int32_t)to_copy;
    }

    while (true) {
        uint8_t rec_type = 0;
        uint16_t rec_len = 0;
        if (!tls_recv_record(&rec_type, &rec_len)) {
            if (g_tls.last_err < 0) {
                g_tls.state = TLS_STATE_ERROR;
                return -1;
            }
            g_tls.state = TLS_STATE_INIT;
            return 0;
        }

        if (rec_type == TLS_CT_HANDSHAKE) {
            if (g_tls.is_tls13 && rec_len >= 4U) {
                uint32_t hpos = 0U;
                while ((hpos + 4U) <= rec_len) {
                    uint8_t  ht = g_tls.rx_rec_buf[hpos];
                    uint32_t hl = ((uint32_t)g_tls.rx_rec_buf[hpos + 1U] << 16) |
                                  ((uint32_t)g_tls.rx_rec_buf[hpos + 2U] << 8)  |
                                  ((uint32_t)g_tls.rx_rec_buf[hpos + 3U]);
                    if ((hpos + 4U + hl) > rec_len) break;
                    if (ht == 24U && hl >= 1U) {
                        uint8_t req_upd = g_tls.rx_rec_buf[hpos + 4U];
                        tls_hkdf_expand_label(g_tls.tls13_s_app_secret, "traffic upd", NULL, 0,
                                              g_tls.tls13_s_app_secret, TLS_HASH_LEN);
                        tls13_derive_traffic_keys(g_tls.tls13_s_app_secret, g_tls.server_write_key, g_tls.server_write_iv);
                        g_tls.rx_seq_num = 0;
                        if (req_upd == 1U) {
                            uint8_t ku_msg[5] = { 24U, 0x00U, 0x00U, 0x01U, 0x00U };
                            if (tls_send_record(TLS_CT_HANDSHAKE, ku_msg, sizeof(ku_msg))) {
                                tls_hkdf_expand_label(g_tls.tls13_c_app_secret, "traffic upd", NULL, 0,
                                                      g_tls.tls13_c_app_secret, TLS_HASH_LEN);
                                tls13_derive_traffic_keys(g_tls.tls13_c_app_secret, g_tls.client_write_key, g_tls.client_write_iv);
                                g_tls.tx_seq_num = 0;
                            }
                        }
                    }
                    hpos += 4U + hl;
                }
            }
            continue;
        }

        if (rec_type == TLS_CT_CHANGE_CIPHER_SPEC) continue;

        if (rec_type == TLS_CT_ALERT) {
            uint8_t alert_level = (rec_len >= 1U) ? g_tls.rx_rec_buf[0] : 0U;
            uint8_t alert_desc  = (rec_len >= 2U) ? g_tls.rx_rec_buf[1] : 0U;
            g_tls.state = TLS_STATE_INIT;
            if (alert_desc == 0U && alert_level == 1U) return 0;
            g_tls.last_err = -(200 + (int)alert_desc);
            g_tls.state = TLS_STATE_ERROR;
            return -1;
        }

        if (rec_type == TLS_CT_APPLICATION_DATA) {
            if (rec_len == 0U) continue;
            uint32_t to_copy = (max_len < (uint32_t)rec_len) ? max_len : (uint32_t)rec_len;
            tls_memcpy(buffer, g_tls.rx_rec_buf, to_copy);
            if ((uint32_t)rec_len > to_copy) {
                uint32_t rem = (uint32_t)rec_len - to_copy;
                tls_memcpy(g_tls.rx_plain_buf, g_tls.rx_rec_buf + to_copy, rem);
                g_tls.rx_plain_len = rem;
                g_tls.rx_plain_off = 0U;
            }
            return (int32_t)to_copy;
        }
    }
}

static void libtls_close(void) {
    if (g_tls.state == TLS_STATE_ESTABLISHED) {
        uint8_t alert[2] = { TLS_ALERT_LEVEL_WARNING, TLS_ALERT_CLOSE_NOTIFY };
        tls_send_record(TLS_CT_ALERT, alert, sizeof(alert));
    }
    g_tls.state = TLS_STATE_INIT;
    g_tls.crypto_tx_active = false;
    g_tls.crypto_rx_active = false;
    tls_memset(g_tls.master_secret, 0, sizeof(g_tls.master_secret));
    tls_memset(g_tls.tls13_master_secret, 0, sizeof(g_tls.tls13_master_secret));
    tls_memset(g_tls.client_write_key, 0, sizeof(g_tls.client_write_key));
    tls_memset(g_tls.server_write_key, 0, sizeof(g_tls.server_write_key));
}

static int libtls_get_state(void) {
    return (g_tls.state == TLS_STATE_ERROR && g_tls.last_err < 0) ? g_tls.last_err : g_tls.state;
}

bool libtls_hent_api(void* api_ptr) {
    if (!api_ptr) return false;
    libtls_api_t* api = (libtls_api_t*)api_ptr;
    api->init      = libtls_init;
    api->connect   = libtls_connect;
    api->write     = libtls_write;
    api->read      = libtls_read;
    api->close     = libtls_close;
    api->get_state = libtls_get_state;
    return true;
}

