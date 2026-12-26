/* =======================================================================
 * FILE: LibSys/Tls/tls_handshake.c
 * DESCRIPTION: TLS 1.3 / 1.2 ClientHello, ServerHello og handshake-fullføring.
 * ======================================================================= */
#include "tls_internal.h"

bool tls_send_client_hello(const char* hostname) {
    uint8_t msg[TLS_CLIENT_HELLO_BUF_SIZE];
    uint32_t pos = 0;

    uint32_t host_len = tls_strlen(hostname);
    if (host_len > TLS_MAX_SNI_HOST_LEN) host_len = TLS_MAX_SNI_HOST_LEN;

    tls_fill_random(g_tls.client_priv_key, TLS_X25519_KEY_LEN);
    tls_x25519_public_key(g_tls.client_pub_key, g_tls.client_priv_key);

    msg[pos++] = TLS_HS_CLIENT_HELLO;
    uint32_t len_pos = pos;
    pos += 3U;

    msg[pos++] = TLS_VER_MAJOR;
    msg[pos++] = TLS_VER_MINOR_12;

    tls_fill_random(g_tls.client_random, TLS_RANDOM_LEN);
    tls_memcpy(msg + pos, g_tls.client_random, TLS_RANDOM_LEN);
    pos += TLS_RANDOM_LEN;

    tls_fill_random(g_tls.legacy_session_id, TLS_SESSION_ID_LEN);
    msg[pos++] = TLS_SESSION_ID_LEN;
    tls_memcpy(msg + pos, g_tls.legacy_session_id, TLS_SESSION_ID_LEN);
    pos += TLS_SESSION_ID_LEN;

    /* Cipher Suites (3 suites = 6 bytes) */
    write_u16_be(msg + pos, 6U); pos += 2U;
    write_u16_be(msg + pos, TLS13_CS_AES_128_GCM_SHA256); pos += 2U;
    write_u16_be(msg + pos, TLS12_CS_ECDHE_RSA_AES128_GCM_SHA256); pos += 2U;
    write_u16_be(msg + pos, TLS12_CS_ECDHE_ECDSA_AES128_GCM_SHA256); pos += 2U;

    /* Compression Methods: 1 byte, null */
    msg[pos++] = 0x01U;
    msg[pos++] = 0x00U;

    uint32_t ext_len_pos = pos;
    pos += 2U;
    uint32_t ext_start = pos;

    /* Extension 1: SNI */
    if (host_len > 0U) {
        uint16_t sni_list_len = (uint16_t)(host_len + 3U);
        uint16_t sni_ext_len  = (uint16_t)(sni_list_len + 2U);

        write_u16_be(msg + pos, TLS_EXT_SERVER_NAME); pos += 2U;
        write_u16_be(msg + pos, sni_ext_len); pos += 2U;
        write_u16_be(msg + pos, sni_list_len); pos += 2U;
        msg[pos++] = 0x00U; /* host_name */
        write_u16_be(msg + pos, (uint16_t)host_len); pos += 2U;
        tls_memcpy(msg + pos, hostname, host_len);
        pos += host_len;
    }

    /* Extension 2: Supported Groups -> X25519 */
    write_u16_be(msg + pos, TLS_EXT_SUPPORTED_GROUPS); pos += 2U;
    write_u16_be(msg + pos, 4U); pos += 2U;
    write_u16_be(msg + pos, 2U); pos += 2U;
    write_u16_be(msg + pos, TLS_NAMED_GROUP_X25519); pos += 2U;

    /* Extension 4: Signature Algorithms (6 algoritmer = 12 bytes) */
    write_u16_be(msg + pos, TLS_EXT_SIGNATURE_ALGORITHMS); pos += 2U;
    write_u16_be(msg + pos, 14U); pos += 2U;
    write_u16_be(msg + pos, 12U); pos += 2U;
    write_u16_be(msg + pos, TLS_SIG_ECDSA_SECP256R1_SHA256); pos += 2U;
    write_u16_be(msg + pos, TLS_SIG_ECDSA_SECP384R1_SHA384); pos += 2U;
    write_u16_be(msg + pos, TLS_SIG_RSA_PSS_RSAE_SHA256); pos += 2U;
    write_u16_be(msg + pos, TLS_SIG_RSA_PSS_RSAE_SHA384); pos += 2U;
    write_u16_be(msg + pos, TLS_SIG_RSA_PKCS1_SHA256); pos += 2U;
    write_u16_be(msg + pos, TLS_SIG_RSA_PKCS1_SHA384); pos += 2U;

    /* Extension 4b: ALPN -> http/1.1 (0x0010) */
    write_u16_be(msg + pos, TLS_EXT_ALPN); pos += 2U;
    write_u16_be(msg + pos, 11U);     pos += 2U;
    write_u16_be(msg + pos, 9U);      pos += 2U;
    msg[pos++] = 8U;
    msg[pos++] = 'h'; msg[pos++] = 't'; msg[pos++] = 't'; msg[pos++] = 'p';
    msg[pos++] = '/'; msg[pos++] = '1'; msg[pos++] = '.'; msg[pos++] = '1';

    /* Extension 5: Supported Versions -> TLS 1.3 og TLS 1.2 */
    write_u16_be(msg + pos, TLS_EXT_SUPPORTED_VERSIONS); pos += 2U;
    write_u16_be(msg + pos, 5U); pos += 2U;
    msg[pos++] = 4U;
    write_u16_be(msg + pos, TLS_VER_13); pos += 2U;
    write_u16_be(msg + pos, TLS_VER_12); pos += 2U;

    /* Extension 6: Key Share -> X25519 */
    const uint16_t share_entry_len = 4U + TLS_X25519_KEY_LEN;
    write_u16_be(msg + pos, TLS_EXT_KEY_SHARE); pos += 2U;
    write_u16_be(msg + pos, share_entry_len + 2U); pos += 2U;
    write_u16_be(msg + pos, share_entry_len); pos += 2U;
    write_u16_be(msg + pos, TLS_NAMED_GROUP_X25519); pos += 2U;
    write_u16_be(msg + pos, TLS_X25519_KEY_LEN); pos += 2U;
    tls_memcpy(msg + pos, g_tls.client_pub_key, TLS_X25519_KEY_LEN);
    pos += TLS_X25519_KEY_LEN;

    /* Extension 7: PSK Key Exchange Modes -> psk_dhe_ke (0x01) */
    write_u16_be(msg + pos, TLS_EXT_PSK_KEY_EXCHANGE_MODES); pos += 2U;
    write_u16_be(msg + pos, 2U);      pos += 2U;
    msg[pos++] = 1U;
    msg[pos++] = 1U;

    uint16_t ext_total = (uint16_t)(pos - ext_start);
    write_u16_be(msg + ext_len_pos, ext_total);

    uint32_t body_len = pos - TLS_HS_HDR_LEN;
    msg[len_pos]      = (uint8_t)((body_len >> 16) & 0xFFU);
    msg[len_pos + 1U] = (uint8_t)((body_len >> 8) & 0xFFU);
    msg[len_pos + 2U] = (uint8_t)(body_len & 0xFFU);

    transcript_append(msg, pos);
    return tls_send_record(TLS_CT_HANDSHAKE, msg, (uint16_t)pos);
}

bool tls_parse_server_hello(const uint8_t* body, uint32_t hs_len) {
    const uint32_t min_sh_len = 2U + TLS_RANDOM_LEN + 1U + 3U;
    if (hs_len < min_sh_len) return false;
    tls_memcpy(g_tls.server_random, body + 2U, TLS_RANDOM_LEN);

    uint8_t sid_len = body[2U + TLS_RANDOM_LEN];
    uint32_t off = 2U + TLS_RANDOM_LEN + 1U + (uint32_t)sid_len;
    if ((off + 3U) > hs_len) return false;

    g_tls.negotiated_cipher = (uint16_t)(((uint16_t)body[off] << 8) | body[off + 1U]);
    off += 3U;

    uint16_t selected_ver = TLS_VER_12;
    if ((off + 2U) <= hs_len) {
        uint16_t ext_total = (uint16_t)(((uint16_t)body[off] << 8) | body[off + 1U]);
        off += 2U;
        uint32_t ext_end = off + ext_total;
        if (ext_end > hs_len) return false;

        while ((off + 4U) <= ext_end) {
            uint16_t ext_type = (uint16_t)(((uint16_t)body[off] << 8) | body[off + 1U]);
            uint16_t ext_len  = (uint16_t)(((uint16_t)body[off + 2U] << 8) | body[off + 3U]);
            off += 4U;
            if ((off + ext_len) > ext_end) return false;

            if (ext_type == TLS_EXT_SUPPORTED_VERSIONS && ext_len == 2U) {
                selected_ver = (uint16_t)(((uint16_t)body[off] << 8) | body[off + 1U]);
            } else if (ext_type == TLS_EXT_KEY_SHARE && ext_len == (4U + TLS_X25519_KEY_LEN)) {
                uint16_t grp  = (uint16_t)(((uint16_t)body[off] << 8) | body[off + 1U]);
                uint16_t klen = (uint16_t)(((uint16_t)body[off + 2U] << 8) | body[off + 3U]);
                if (grp == TLS_NAMED_GROUP_X25519 && klen == TLS_X25519_KEY_LEN) {
                    tls_memcpy(g_tls.server_pub_key, body + off + 4U, TLS_X25519_KEY_LEN);
                    g_tls.has_server_pub_key = true;
                }
            }
            off += ext_len;
        }
    }

    if (selected_ver == TLS_VER_13) {
        g_tls.is_tls13 = true;
        return (g_tls.negotiated_cipher == TLS13_CS_AES_128_GCM_SHA256 && g_tls.has_server_pub_key);
    }

    g_tls.is_tls13 = false;
    return (g_tls.negotiated_cipher == TLS12_CS_ECDHE_RSA_AES128_GCM_SHA256 ||
            g_tls.negotiated_cipher == TLS12_CS_ECDHE_ECDSA_AES128_GCM_SHA256);
}

bool tls13_complete_handshake(void) {
    uint8_t shared_secret[TLS_X25519_KEY_LEN];
    if (tls_x25519_shared_secret(shared_secret, g_tls.client_priv_key, g_tls.server_pub_key) != 0) {
        g_tls.last_err = -411; return false;
    }

    uint8_t zeros[TLS_HASH_LEN];
    tls_memset(zeros, 0, TLS_HASH_LEN);

    uint8_t empty_hash[TLS_HASH_LEN];
    tls_sha256(NULL, 0, empty_hash);

    uint8_t early_secret[TLS_HASH_LEN];
    tls_hkdf_extract(zeros, TLS_HASH_LEN, zeros, TLS_HASH_LEN, early_secret);

    uint8_t derived_early[TLS_HASH_LEN];
    tls_derive_secret(early_secret, "derived", empty_hash, derived_early);

    uint8_t handshake_secret[TLS_HASH_LEN];
    tls_hkdf_extract(derived_early, TLS_HASH_LEN, shared_secret, TLS_X25519_KEY_LEN, handshake_secret);
    tls_memset(shared_secret, 0, TLS_X25519_KEY_LEN);

    uint8_t ch_sh_hash[TLS_HASH_LEN];
    tls_sha256(g_tls.hs_transcript, g_tls.hs_transcript_len, ch_sh_hash);

    tls_derive_secret(handshake_secret, "c hs traffic", ch_sh_hash, g_tls.tls13_c_hs_secret);
    tls_derive_secret(handshake_secret, "s hs traffic", ch_sh_hash, g_tls.tls13_s_hs_secret);

    uint8_t derived_hs[TLS_HASH_LEN];
    tls_derive_secret(handshake_secret, "derived", empty_hash, derived_hs);
    tls_hkdf_extract(derived_hs, TLS_HASH_LEN, zeros, TLS_HASH_LEN, g_tls.tls13_master_secret);

    tls13_derive_traffic_keys(g_tls.tls13_s_hs_secret, g_tls.server_write_key, g_tls.server_write_iv);
    g_tls.crypto_rx_active = true;
    g_tls.rx_seq_num = 0;

    uint8_t* hs_stream = (uint8_t*)g_tls.cfg.alloc(TLS_HS_STREAM_CAP);
    if (!hs_stream) return false;
    uint32_t stream_len = 0;
    bool got_server_finished = false;

    while (!got_server_finished) {
        uint8_t rec_type = 0;
        uint16_t rec_len = 0;
        if (!tls_recv_record(&rec_type, &rec_len)) {
            if (g_tls.last_err == 0) g_tls.last_err = -412;
            g_tls.cfg.free(hs_stream);
            return false;
        }
        if (rec_type == TLS_CT_CHANGE_CIPHER_SPEC) continue;
        if (rec_type != TLS_CT_HANDSHAKE || (stream_len + rec_len) > TLS_HS_STREAM_CAP) {
            g_tls.last_err = -(420 + (int)rec_type); g_tls.cfg.free(hs_stream);
            return false;
        }

        tls_memcpy(hs_stream + stream_len, g_tls.rx_rec_buf, rec_len);
        stream_len += rec_len;

        uint32_t pos = 0;
        while ((pos + TLS_HS_HDR_LEN) <= stream_len) {
            uint8_t hs_type = hs_stream[pos];
            uint32_t hs_len = ((uint32_t)hs_stream[pos + 1U] << 16) |
                              ((uint32_t)hs_stream[pos + 2U] << 8)  |
                              ((uint32_t)hs_stream[pos + 3U]);
            if ((pos + TLS_HS_HDR_LEN + hs_len) > stream_len) break;

            if (hs_type == TLS_HS_FINISHED) {
                if (hs_len != TLS_HASH_LEN) {
g_tls.cfg.free(hs_stream);
return false;
}
uint8_t fin_key[TLS_HASH_LEN];
tls_hkdf_expand_label(g_tls.tls13_s_hs_secret, "finished", NULL, 0, fin_key, TLS_HASH_LEN);
uint8_t tr_hash[TLS_HASH_LEN];
tls_sha256(g_tls.hs_transcript, g_tls.hs_transcript_len, tr_hash);
uint8_t expected_verify[TLS_HASH_LEN];
tls_hmac_sha256(fin_key, TLS_HASH_LEN, tr_hash, TLS_HASH_LEN, expected_verify);
uint8_t diff = 0;
for (uint32_t i = 0; i < TLS_HASH_LEN; i++) {
diff |= (uint8_t)(hs_stream[pos + TLS_HS_HDR_LEN + i] ^ expected_verify[i]);
}
if (diff != 0U) {
g_tls.last_err = -415; g_tls.cfg.free(hs_stream);
return false;
}
transcript_append(hs_stream + pos, TLS_HS_HDR_LEN + hs_len);
got_server_finished = true;
pos += TLS_HS_HDR_LEN + hs_len;
break;
} else {
if (hs_type == TLS_HS_CERTIFICATE_REQUEST) {
g_tls.server_cert_requested = true;
}
transcript_append(hs_stream + pos, TLS_HS_HDR_LEN + hs_len);
}
pos += TLS_HS_HDR_LEN + hs_len;
}
if (pos > 0U) {
uint32_t rem = stream_len - pos;
for (uint32_t i = 0; i < rem; i++) hs_stream[i] = hs_stream[pos + i];
stream_len = rem;
}
}
g_tls.cfg.free(hs_stream);
uint8_t srv_fin_hash[TLS_HASH_LEN];
tls_sha256(g_tls.hs_transcript, g_tls.hs_transcript_len, srv_fin_hash);
tls_derive_secret(g_tls.tls13_master_secret, "c ap traffic", srv_fin_hash, g_tls.tls13_c_app_secret);
tls_derive_secret(g_tls.tls13_master_secret, "s ap traffic", srv_fin_hash, g_tls.tls13_s_app_secret);
uint8_t ccs = 0x01U;
if (!tls_send_record(TLS_CT_CHANGE_CIPHER_SPEC, &ccs, 1U)) return false;
tls13_derive_traffic_keys(g_tls.tls13_c_hs_secret, g_tls.client_write_key, g_tls.client_write_iv);
g_tls.crypto_tx_active = true;
g_tls.tx_seq_num = 0;
if (g_tls.server_cert_requested) {
uint8_t empty_cert[8] = { TLS_HS_CERTIFICATE, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00 };
transcript_append(empty_cert, sizeof(empty_cert));
if (!tls_send_record(TLS_CT_HANDSHAKE, empty_cert, sizeof(empty_cert))) return false;
}
uint8_t c_fin_key[TLS_HASH_LEN];
tls_hkdf_expand_label(g_tls.tls13_c_hs_secret, "finished", NULL, 0, c_fin_key, TLS_HASH_LEN);
uint8_t c_tr_hash[TLS_HASH_LEN];
tls_sha256(g_tls.hs_transcript, g_tls.hs_transcript_len, c_tr_hash);
uint8_t c_fin_msg[TLS_HS_HDR_LEN + TLS_HASH_LEN];
c_fin_msg[0] = TLS_HS_FINISHED;
c_fin_msg[1] = 0x00U;
c_fin_msg[2] = 0x00U;
c_fin_msg[3] = TLS_HASH_LEN;
tls_hmac_sha256(c_fin_key, TLS_HASH_LEN, c_tr_hash, TLS_HASH_LEN, c_fin_msg + TLS_HS_HDR_LEN);
if (!tls_send_record(TLS_CT_HANDSHAKE, c_fin_msg, sizeof(c_fin_msg))) return false;
tls13_derive_traffic_keys(g_tls.tls13_c_app_secret, g_tls.client_write_key, g_tls.client_write_iv);
tls13_derive_traffic_keys(g_tls.tls13_s_app_secret, g_tls.server_write_key, g_tls.server_write_iv);
g_tls.tx_seq_num = 0;
g_tls.rx_seq_num = 0;
g_tls.state = TLS_STATE_ESTABLISHED;
g_tls.read_max_spins = TLS_DATA_MAX_SPINS;
return true;
}
bool tls12_complete_handshake(uint32_t initial_pos, uint16_t initial_rec_len) {
bool done = false;
uint32_t pos = initial_pos;
uint16_t rec_len = initial_rec_len;
while (!done) {
while ((pos + TLS_HS_HDR_LEN) <= rec_len) {
uint8_t hs_type = g_tls.rx_rec_buf[pos];
uint32_t hs_len = ((uint32_t)g_tls.rx_rec_buf[pos + 1U] << 16) |
((uint32_t)g_tls.rx_rec_buf[pos + 2U] << 8)  |
((uint32_t)g_tls.rx_rec_buf[pos + 3U]);
if ((pos + TLS_HS_HDR_LEN + hs_len) > rec_len) return false;
transcript_append(g_tls.rx_rec_buf + pos, TLS_HS_HDR_LEN + hs_len);
const uint8_t* body = g_tls.rx_rec_buf + pos + TLS_HS_HDR_LEN;
if (hs_type == TLS_HS_SERVER_KEY_EXCHANGE) {
if (hs_len < 4U || body[0] != 0x03U ||
(((uint16_t)body[1] << 8) | body[2]) != TLS_NAMED_GROUP_X25519 ||
body[3] != TLS_X25519_KEY_LEN) {
return false;
}
tls_memcpy(g_tls.server_pub_key, body + 4U, TLS_X25519_KEY_LEN);
g_tls.has_server_pub_key = true;
} else if (hs_type == TLS_HS_CERTIFICATE_REQUEST) {
g_tls.server_cert_requested = true;
} else if (hs_type == TLS_HS_SERVER_HELLO_DONE) {
done = true;
}
pos += TLS_HS_HDR_LEN + hs_len;
}
if (!done) {
uint8_t rec_type = 0;
if (!tls_recv_record(&rec_type, &rec_len) || rec_type != TLS_CT_HANDSHAKE) return false;
pos = 0;
}
}
if (!g_tls.has_server_pub_key) return false;
uint8_t pre_master[TLS_X25519_KEY_LEN];
if (tls_x25519_shared_secret(pre_master, g_tls.client_priv_key, g_tls.server_pub_key) != 0) return false;
uint8_t seed[TLS_RANDOM_LEN * 2U];
tls_memcpy(seed, g_tls.client_random, TLS_RANDOM_LEN);
tls_memcpy(seed + TLS_RANDOM_LEN, g_tls.server_random, TLS_RANDOM_LEN);
tls_prf_sha256(pre_master, TLS_X25519_KEY_LEN, "master secret", seed, sizeof(seed),
g_tls.master_secret, TLS12_MASTER_SECRET_LEN);
tls_memcpy(seed, g_tls.server_random, TLS_RANDOM_LEN);
tls_memcpy(seed + TLS_RANDOM_LEN, g_tls.client_random, TLS_RANDOM_LEN);
uint8_t kb[TLS12_KEY_BLOCK_LEN];
tls_prf_sha256(g_tls.master_secret, TLS12_MASTER_SECRET_LEN, "key expansion", seed, sizeof(seed),
kb, sizeof(kb));
tls_memcpy(g_tls.client_write_key, kb, TLS_AES128_KEY_LEN);
tls_memcpy(g_tls.server_write_key, kb + TLS_AES128_KEY_LEN, TLS_AES128_KEY_LEN);
tls_memcpy(g_tls.client_write_iv,  kb + (TLS_AES128_KEY_LEN * 2U), TLS12_IMPLICIT_IV_LEN);
tls_memcpy(g_tls.server_write_iv,  kb + (TLS_AES128_KEY_LEN * 2U) + TLS12_IMPLICIT_IV_LEN, TLS12_IMPLICIT_IV_LEN);
if (g_tls.server_cert_requested) {
uint8_t ec[7] = { TLS_HS_CERTIFICATE, 0, 0, 3, 0, 0, 0 };
transcript_append(ec, sizeof(ec));
if (!tls_send_record(TLS_CT_HANDSHAKE, ec, sizeof(ec))) return false;
}
uint8_t cke[TLS_HS_HDR_LEN + 1U + TLS_X25519_KEY_LEN] = {
TLS_HS_CLIENT_KEY_EXCHANGE, 0, 0, 1U + TLS_X25519_KEY_LEN, TLS_X25519_KEY_LEN
};
tls_memcpy(cke + TLS_HS_HDR_LEN + 1U, g_tls.client_pub_key, TLS_X25519_KEY_LEN);
transcript_append(cke, sizeof(cke));
if (!tls_send_record(TLS_CT_HANDSHAKE, cke, sizeof(cke))) return false;
uint8_t ccs = 0x01U;
if (!tls_send_record(TLS_CT_CHANGE_CIPHER_SPEC, &ccs, 1U)) return false;
g_tls.crypto_tx_active = true;
g_tls.tx_seq_num = 0;
uint8_t hs_hash[TLS_HASH_LEN];
uint8_t fin[TLS_HS_HDR_LEN + TLS12_VERIFY_DATA_LEN] = {
TLS_HS_FINISHED, 0, 0, TLS12_VERIFY_DATA_LEN
};
tls_sha256(g_tls.hs_transcript, g_tls.hs_transcript_len, hs_hash);
tls_prf_sha256(g_tls.master_secret, TLS12_MASTER_SECRET_LEN, "client finished",
hs_hash, TLS_HASH_LEN, fin + TLS_HS_HDR_LEN, TLS12_VERIFY_DATA_LEN);
transcript_append(fin, sizeof(fin));
if (!tls_send_record(TLS_CT_HANDSHAKE, fin, sizeof(fin))) return false;
uint8_t st = 0;
uint16_t sl = 0;
if (!tls_recv_record(&st, &sl) || st != TLS_CT_CHANGE_CIPHER_SPEC) return false;
g_tls.crypto_rx_active = true;
g_tls.rx_seq_num = 0;
const uint16_t expected_fin_len = TLS_HS_HDR_LEN + TLS12_VERIFY_DATA_LEN;
if (!tls_recv_record(&st, &sl) || st != TLS_CT_HANDSHAKE || sl != expected_fin_len) return false;
g_tls.state = TLS_STATE_ESTABLISHED;
g_tls.read_max_spins = TLS_DATA_MAX_SPINS;
return true;
}

