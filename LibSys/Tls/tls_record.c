/* =======================================================================
 * FILE: LibSys/Tls/tls_record.c
 * DESCRIPTION: Record Layer for TLS 1.3 (AEAD med indre ContentType) og TLS 1.2.
 * ======================================================================= */
#include "tls_internal.h"

bool tls_tcp_read_exact(uint8_t* dst, uint32_t len) {
    uint32_t got = 0;
    uint32_t idle_spins = 0;
    uint64_t last_tick = g_tls.cfg.get_ticks ? g_tls.cfg.get_ticks() : 0ULL;

    while (got != len) {
        if (g_tls.cfg.net_poll) g_tls.cfg.net_poll();
        uint32_t n = g_tls.cfg.tcp_recv(dst + got, len - got);
        if (n > 0) {
            got += n;
            idle_spins = 0;
            if (g_tls.cfg.get_ticks) last_tick = g_tls.cfg.get_ticks();
        } else {
            if (g_tls.cfg.tcp_state && g_tls.cfg.tcp_state() == 0) {
                if (g_tls.cfg.net_poll) g_tls.cfg.net_poll();
                uint32_t last_n = g_tls.cfg.tcp_recv(dst + got, len - got);
                if (last_n > 0) {
                    got += last_n;
                    continue;
                }
                return false;
            }
            if (g_tls.cfg.get_ticks) {
                if ((g_tls.cfg.get_ticks() - last_tick) > TLS_DEFAULT_READ_TIMEOUT_TICKS) return false;
            } else {
                idle_spins++;
                if (idle_spins > g_tls.read_max_spins) return false;
            }
            asm volatile ("hlt");
        }
    }
    return true;
}

bool tls_send_record(uint8_t content_type, const uint8_t* payload, uint16_t len) {
    if (!g_tls.cfg.tcp_send || !g_tls.cfg.alloc || !g_tls.cfg.free) return false;

    /* Ukryptert record */
    if (!g_tls.crypto_tx_active) {
        uint32_t total = TLS_RECORD_HDR_LEN + (uint32_t)len;
        uint8_t* frame = (uint8_t*)g_tls.cfg.alloc(total);
        if (!frame) return false;

        frame[0] = content_type;
        frame[1] = TLS_VER_MAJOR;
        frame[2] = TLS_VER_MINOR_12;
        frame[3] = (uint8_t)(len >> 8);
        frame[4] = (uint8_t)(len & 0xFFU);

        if (payload && len > 0) {
            tls_memcpy(frame + TLS_RECORD_HDR_LEN, payload, len);
        }

        bool ok = g_tls.cfg.tcp_send(frame, (uint16_t)total);
        g_tls.cfg.free(frame);
        return ok;
    }

    /* Kryptert TLS 1.3 Record */
    if (g_tls.is_tls13) {
        uint16_t inner_len = (uint16_t)(len + 1U);
        uint16_t enc_len   = (uint16_t)(inner_len + TLS_GCM_TAG_LEN);
        uint32_t total     = TLS_RECORD_HDR_LEN + (uint32_t)enc_len;

        uint8_t* frame = (uint8_t*)g_tls.cfg.alloc(total);
        uint8_t* inner = (uint8_t*)g_tls.cfg.alloc(inner_len);
        if (!frame || !inner) {
            if (frame) g_tls.cfg.free(frame);
            if (inner) g_tls.cfg.free(inner);
            return false;
        }

        if (payload && len > 0) tls_memcpy(inner, payload, len);
        inner[len] = content_type;

        uint8_t nonce[TLS_GCM_IV_LEN];
        tls13_build_nonce(nonce, g_tls.client_write_iv, g_tls.tx_seq_num);

        frame[0] = TLS_CT_APPLICATION_DATA;
        frame[1] = TLS_VER_MAJOR;
        frame[2] = TLS_VER_MINOR_12;
        frame[3] = (uint8_t)(enc_len >> 8);
        frame[4] = (uint8_t)(enc_len & 0xFFU);

        tls_aes128_gcm_encrypt(g_tls.client_write_key, nonce, frame, TLS_RECORD_HDR_LEN,
                               inner, inner_len,
                               frame + TLS_RECORD_HDR_LEN,
                               frame + TLS_RECORD_HDR_LEN + inner_len);

        g_tls.tx_seq_num++;
        bool ok = g_tls.cfg.tcp_send(frame, (uint16_t)total);
        g_tls.cfg.free(inner);
        g_tls.cfg.free(frame);
        return ok;
    }

    /* Kryptert TLS 1.2 Record */
    uint16_t enc_payload_len = (uint16_t)(TLS12_EXPLICIT_IV_LEN + len + TLS_GCM_TAG_LEN);
    uint32_t total = TLS_RECORD_HDR_LEN + (uint32_t)enc_payload_len;
    uint8_t* frame = (uint8_t*)g_tls.cfg.alloc(total);
    if (!frame) return false;

    uint8_t explicit_iv[TLS12_EXPLICIT_IV_LEN];
    write_u64_be(explicit_iv, g_tls.tx_seq_num);

    uint8_t nonce[TLS_GCM_IV_LEN];
    tls_memcpy(nonce, g_tls.client_write_iv, TLS12_IMPLICIT_IV_LEN);
    tls_memcpy(nonce + TLS12_IMPLICIT_IV_LEN, explicit_iv, TLS12_EXPLICIT_IV_LEN);

    uint8_t aad[TLS12_AAD_LEN];
    tls_memcpy(aad, explicit_iv, TLS12_EXPLICIT_IV_LEN);
    aad[8]  = content_type;
    aad[9]  = TLS_VER_MAJOR;
    aad[10] = TLS_VER_MINOR_12;
    aad[11] = (uint8_t)(len >> 8);
    aad[12] = (uint8_t)(len & 0xFFU);

    frame[0] = content_type;
    frame[1] = TLS_VER_MAJOR;
    frame[2] = TLS_VER_MINOR_12;
    frame[3] = (uint8_t)(enc_payload_len >> 8);
    frame[4] = (uint8_t)(enc_payload_len & 0xFFU);

    const uint32_t cipher_off = TLS_RECORD_HDR_LEN + TLS12_EXPLICIT_IV_LEN;
    tls_memcpy(frame + TLS_RECORD_HDR_LEN, explicit_iv, TLS12_EXPLICIT_IV_LEN);
    tls_aes128_gcm_encrypt(g_tls.client_write_key, nonce, aad, TLS12_AAD_LEN,
                           payload, len, frame + cipher_off, frame + cipher_off + len);

    g_tls.tx_seq_num++;
    bool ok = g_tls.cfg.tcp_send(frame, (uint16_t)total);
    g_tls.cfg.free(frame);
    return ok;
}

bool tls_recv_record(uint8_t* out_type, uint16_t* out_len) {
    uint8_t hdr[TLS_RECORD_HDR_LEN];
    if (!tls_tcp_read_exact(hdr, TLS_RECORD_HDR_LEN)) return false;

    uint8_t type = hdr[0];
    uint16_t raw_len = (uint16_t)(((uint16_t)hdr[3] << 8) | hdr[4]);
    if (raw_len > TLS_RX_BUF_CAP) { g_tls.last_err = -431; return false; }

    if (raw_len > 0U) {
        if (!tls_tcp_read_exact(g_tls.rx_rec_buf, raw_len)) { g_tls.last_err = -432; return false; }
    }

    if (!g_tls.crypto_rx_active) {
        *out_type = type;
        *out_len = raw_len;
        return true;
    }

    if (g_tls.is_tls13 && type == TLS_CT_CHANGE_CIPHER_SPEC) {
        *out_type = type;
        *out_len = raw_len;
        return true;
    }

    /* Dekrypter TLS 1.3 Record */
    if (g_tls.is_tls13) {
        if (type == TLS_CT_ALERT && raw_len >= 2U) {
            g_tls.last_err = -(200 + (int)g_tls.rx_rec_buf[1]);
            return false;
        }
        const uint16_t min_tls13_rec = TLS_GCM_TAG_LEN + 1U;
        if (type != TLS_CT_APPLICATION_DATA || raw_len < min_tls13_rec) {
            g_tls.last_err = -(300 + (int)type);
            return false;
        }
        uint16_t inner_len = (uint16_t)(raw_len - TLS_GCM_TAG_LEN);

        uint8_t nonce[TLS_GCM_IV_LEN];
        tls13_build_nonce(nonce, g_tls.server_write_iv, g_tls.rx_seq_num);

        uint8_t* dec_buf = (uint8_t*)g_tls.cfg.alloc(inner_len);
        if (!dec_buf) return false;
        int gcm_ok = tls_aes128_gcm_decrypt(g_tls.server_write_key, nonce, hdr, TLS_RECORD_HDR_LEN,
                                            g_tls.rx_rec_buf, inner_len,
                                            g_tls.rx_rec_buf + inner_len,
                                            dec_buf);
        if (gcm_ok == 0) tls_memcpy(g_tls.rx_rec_buf, dec_buf, inner_len);
        g_tls.cfg.free(dec_buf);
        if (gcm_ok != 0) {
            g_tls.last_err = -(500 + (int)(g_tls.rx_seq_num & 0x3FU));
            return false;
        }
        g_tls.rx_seq_num++;

        uint32_t end = inner_len;
        while (end > 0U && g_tls.rx_rec_buf[end - 1U] == 0x00U) {
            end--;
        }
        if (end == 0U) return false;

        *out_type = g_tls.rx_rec_buf[end - 1U];
        *out_len  = (uint16_t)(end - 1U);
        return true;
    }

    /* Dekrypter TLS 1.2 Record */
    const uint16_t min_tls12_rec = TLS12_EXPLICIT_IV_LEN + TLS_GCM_TAG_LEN;
    if (raw_len < min_tls12_rec) return false;
    uint16_t plain_len = (uint16_t)(raw_len - min_tls12_rec);

    uint8_t nonce[TLS_GCM_IV_LEN];
    tls_memcpy(nonce, g_tls.server_write_iv, TLS12_IMPLICIT_IV_LEN);
    tls_memcpy(nonce + TLS12_IMPLICIT_IV_LEN, g_tls.rx_rec_buf, TLS12_EXPLICIT_IV_LEN);

    uint8_t aad[TLS12_AAD_LEN];
    write_u64_be(aad, g_tls.rx_seq_num);
    aad[8]  = type;
    aad[9]  = TLS_VER_MAJOR;
    aad[10] = TLS_VER_MINOR_12;
    aad[11] = (uint8_t)(plain_len >> 8);
    aad[12] = (uint8_t)(plain_len & 0xFFU);

    uint8_t* dec_buf = (plain_len > 0U) ? (uint8_t*)g_tls.cfg.alloc(plain_len) : NULL;
    if (plain_len > 0U && !dec_buf) return false;
    int gcm_ok = tls_aes128_gcm_decrypt(g_tls.server_write_key, nonce, aad, TLS12_AAD_LEN,
                                        g_tls.rx_rec_buf + TLS12_EXPLICIT_IV_LEN, plain_len,
                                        g_tls.rx_rec_buf + TLS12_EXPLICIT_IV_LEN + plain_len,
                                        dec_buf);
    if (gcm_ok == 0 && plain_len > 0U) tls_memcpy(g_tls.rx_rec_buf, dec_buf, plain_len);
    if (dec_buf) g_tls.cfg.free(dec_buf);
    if (gcm_ok != 0) {
        return false;
    }

    g_tls.rx_seq_num++;
    *out_type = type;
    *out_len = plain_len;
    return true;
}

