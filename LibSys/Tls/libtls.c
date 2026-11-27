/* =======================================================================
 * FILE: LibSys/Tls/libtls.c (DEL 1/4)
 * DESCRIPTION: TLS 1.3 (RFC 8446) & TLS 1.2 (RFC 5246) Record/Handshake Engine.
 *              Støtter X25519 ECDHE + AES-128-GCM + SHA-256 + SNI.
 * ======================================================================= */
#include "libtls.h"

/* Eksterne kryptografiske funksjoner fra tls_sha256.c, tls_x25519.c og tls_aes_gcm.c */
extern void tls_sha256(const uint8_t* data, size_t len, uint8_t* out);
extern void tls_hmac_sha256(const uint8_t* key, size_t key_len,
                            const uint8_t* data, size_t data_len,
                            uint8_t* out);
extern void tls_prf_sha256(const uint8_t* secret, size_t secret_len,
                           const char* label,
                           const uint8_t* seed, size_t seed_len,
                           uint8_t* out, size_t out_len);
extern void tls_hkdf_extract(const uint8_t* salt, size_t salt_len,
                             const uint8_t* ikm, size_t ikm_len,
                             uint8_t* prk);
extern void tls_hkdf_expand_label(const uint8_t* secret,
                                  const char* label,
                                  const uint8_t* context, size_t context_len,
                                  uint8_t* out, size_t out_len);
extern void tls_derive_secret(const uint8_t* secret,
                              const char* label,
                              const uint8_t* transcript_hash,
                              uint8_t* out);

extern void tls_x25519_public_key(uint8_t* public_key,
                                  const uint8_t* private_key);
extern int  tls_x25519_shared_secret(uint8_t* shared_secret,
                                     const uint8_t* private_key,
                                     const uint8_t* peer_public_key);

extern void tls_aes128_gcm_encrypt(const uint8_t* key,
                                   const uint8_t* iv,
                                   const uint8_t* aad, size_t aad_len,
                                   const uint8_t* plaintext, size_t len,
                                   uint8_t* ciphertext,
                                   uint8_t* tag);
extern int  tls_aes128_gcm_decrypt(const uint8_t* key,
                                   const uint8_t* iv,
                                   const uint8_t* aad, size_t aad_len,
                                   const uint8_t* ciphertext, size_t len,
                                   const uint8_t* tag,
                                   uint8_t* plaintext);

/* Content Types */
#define TLS_CT_CHANGE_CIPHER_SPEC               20U
#define TLS_CT_ALERT                            21U
#define TLS_CT_HANDSHAKE                        22U
#define TLS_CT_APPLICATION_DATA                 23U

/* Versjoner */
#define TLS_VER_MAJOR                           3U
#define TLS_VER_MINOR_12                        3U
#define TLS_VER_13                              0x0304U
#define TLS_VER_12                              0x0303U

/* Handshake-meldingstyper */
#define TLS_HS_CLIENT_HELLO                     1U
#define TLS_HS_SERVER_HELLO                     2U
#define TLS_HS_NEW_SESSION_TICKET               4U
#define TLS_HS_ENCRYPTED_EXTENSIONS             8U
#define TLS_HS_CERTIFICATE                      11U
#define TLS_HS_SERVER_KEY_EXCHANGE              12U
#define TLS_HS_CERTIFICATE_REQUEST              13U
#define TLS_HS_SERVER_HELLO_DONE                14U
#define TLS_HS_CERTIFICATE_VERIFY               15U
#define TLS_HS_CLIENT_KEY_EXCHANGE              16U
#define TLS_HS_FINISHED                         20U

/* Cipher Suites & X25519 */
#define TLS13_CS_AES_128_GCM_SHA256             0x1301U
#define TLS12_CS_ECDHE_RSA_AES128_GCM_SHA256    0xC02FU
#define TLS12_CS_ECDHE_ECDSA_AES128_GCM_SHA256  0xC02BU
#define TLS_NAMED_GROUP_X25519                  0x001DU

/* TLS Extensions (RFC 6066 & RFC 8446) */
#define TLS_EXT_SERVER_NAME                     0x0000U
#define TLS_EXT_SUPPORTED_GROUPS                0x000AU
#define TLS_EXT_EC_POINT_FORMATS                0x000BU
#define TLS_EXT_SIGNATURE_ALGORITHMS            0x000DU
#define TLS_EXT_SUPPORTED_VERSIONS              0x002BU
#define TLS_EXT_KEY_SHARE                       0x0033U

/* Signature Algorithms */
#define TLS_SIG_ECDSA_SECP256R1_SHA256          0x0403U
#define TLS_SIG_ECDSA_SECP384R1_SHA384          0x0503U
#define TLS_SIG_RSA_PSS_RSAE_SHA256             0x0804U
#define TLS_SIG_RSA_PSS_RSAE_SHA384             0x0805U
#define TLS_SIG_RSA_PKCS1_SHA256                0x0401U
#define TLS_SIG_RSA_PKCS1_SHA384                0x0501U

/* Record-, nøkkel- og bufferstørrelser */
#define TLS_RECORD_HDR_LEN                      5U
#define TLS_HS_HDR_LEN                          4U
#define TLS_GCM_TAG_LEN                         16U
#define TLS_GCM_IV_LEN                          12U
#define TLS12_EXPLICIT_IV_LEN                   8U
#define TLS12_IMPLICIT_IV_LEN                   4U
#define TLS12_AAD_LEN                           13U
#define TLS12_VERIFY_DATA_LEN                   12U

#define TLS_RANDOM_LEN                          32U
#define TLS_SESSION_ID_LEN                      32U
#define TLS_X25519_KEY_LEN                      32U
#define TLS_HASH_LEN                            32U
#define TLS_AES128_KEY_LEN                      16U
#define TLS12_MASTER_SECRET_LEN                 48U
#define TLS12_KEY_BLOCK_LEN                     40U

#define TLS_MAX_RECORD_PAYLOAD                  16384U
#define TLS_TRANSCRIPT_CAP                      65536U
#define TLS_RX_BUF_CAP                          17408U
#define TLS_HS_STREAM_CAP                       65536U
#define TLS_CLIENT_HELLO_BUF_SIZE               640U
#define TLS_MAX_SNI_HOST_LEN                    240U

/* Timeout-konstanter (antall hlt-runder ved ~100 Hz timer) */
#define TLS_HANDSHAKE_MAX_SPINS                 600U
#define TLS_DATA_MAX_SPINS                      300U

/* PRNG-konstanter */
#define TLS_PRNG_SEED_DEFAULT                   0x9E3779B9U
#define TLS_PRNG_SEED_FALLBACK                  0xA5A55A5AU

/* Alert-koder */
#define TLS_ALERT_LEVEL_WARNING                 1U
#define TLS_ALERT_CLOSE_NOTIFY                  0U

static libtls_config_t tls_cfg;
static int             tls_state = TLS_STATE_INIT;
static int             tls_last_err = 0;
static uint32_t        prng_state = TLS_PRNG_SEED_DEFAULT;

static bool            is_tls13 = false;
static bool            crypto_tx_active = false;
static bool            crypto_rx_active = false;
static bool            server_cert_requested = false;
static bool            has_server_pub_key = false;

static uint8_t         client_random[TLS_RANDOM_LEN];
static uint8_t         server_random[TLS_RANDOM_LEN];
static uint8_t         legacy_session_id[TLS_SESSION_ID_LEN];
static uint16_t        negotiated_cipher = 0;

static uint8_t         client_priv_key[TLS_X25519_KEY_LEN];
static uint8_t         client_pub_key[TLS_X25519_KEY_LEN];
static uint8_t         server_pub_key[TLS_X25519_KEY_LEN];

static uint8_t         master_secret[TLS12_MASTER_SECRET_LEN];
static uint8_t         client_write_key[TLS_AES128_KEY_LEN];
static uint8_t         server_write_key[TLS_AES128_KEY_LEN];
static uint8_t         client_write_iv[TLS_GCM_IV_LEN];
static uint8_t         server_write_iv[TLS_GCM_IV_LEN];

static uint8_t         tls13_master_secret[TLS_HASH_LEN];
static uint8_t         tls13_c_hs_secret[TLS_HASH_LEN];
static uint8_t         tls13_s_hs_secret[TLS_HASH_LEN];
static uint8_t         tls13_c_app_secret[TLS_HASH_LEN];
static uint8_t         tls13_s_app_secret[TLS_HASH_LEN];

static uint64_t        tx_seq_num = 0;
static uint64_t        rx_seq_num = 0;

static uint8_t*        hs_transcript = NULL;
static uint32_t        hs_transcript_len = 0;

static uint8_t*        rx_rec_buf = NULL;
static uint8_t*        rx_plain_buf = NULL;
static uint32_t        rx_plain_len = 0;
static uint32_t        rx_plain_off = 0;

static uint32_t        tls_read_max_spins = TLS_HANDSHAKE_MAX_SPINS;

static uint32_t tls_rand32(void) {
    uint32_t x = prng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    prng_state = x ? x : TLS_PRNG_SEED_FALLBACK;
    return prng_state;
}

static void tls_fill_random(uint8_t* dst, uint32_t len) {
    for (uint32_t i = 0; i < len; i += 4U) {
        uint32_t r = tls_rand32();
        for (uint32_t b = 0; b < 4U && (i + b) < len; b++) {
            dst[i + b] = (uint8_t)((r >> (b * 8U)) & 0xFFU);
        }
    }
}

static void tls_memset(void* dst, uint8_t val, uint32_t n) {
    uint8_t* d = (uint8_t*)dst;
    for (uint32_t i = 0; i < n; i++) d[i] = val;
}

static void tls_memcpy(void* dst, const void* src, uint32_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = 0; i < n; i++) d[i] = s[i];
}

static uint32_t tls_strlen(const char* s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

static void transcript_append(const uint8_t* data, uint32_t len) {
    if (!hs_transcript || len == 0) return;
    if ((hs_transcript_len + len) <= TLS_TRANSCRIPT_CAP) {
        tls_memcpy(hs_transcript + hs_transcript_len, data, len);
        hs_transcript_len += len;
    }
}

static void write_u64_be(uint8_t out[8], uint64_t val) {
    for (uint32_t i = 0; i < 8U; i++) {
        out[i] = (uint8_t)((val >> (56U - i * 8U)) & 0xFFU);
    }
}

static void tls13_build_nonce(uint8_t nonce[TLS_GCM_IV_LEN],
                              const uint8_t iv[TLS_GCM_IV_LEN],
                              uint64_t seq) {
    tls_memcpy(nonce, iv, TLS_GCM_IV_LEN);
    uint8_t seq_bytes[8];
    write_u64_be(seq_bytes, seq);
    for (uint32_t i = 0; i < 8U; i++) {
        nonce[4U + i] ^= seq_bytes[i];
    }
}

static void tls13_derive_traffic_keys(const uint8_t secret[TLS_HASH_LEN], uint8_t key[TLS_AES128_KEY_LEN], uint8_t iv[TLS_GCM_IV_LEN]) {
    tls_hkdf_expand_label(secret, "key", NULL, 0, key, TLS_AES128_KEY_LEN);
    tls_hkdf_expand_label(secret, "iv",  NULL, 0, iv,  TLS_GCM_IV_LEN);
}

/* =======================================================================
 * FILE: LibSys/Tls/libtls.c (DEL 2/4)
 * DESCRIPTION: Record Layer for TLS 1.3 (AEAD med indre ContentType) og TLS 1.2.
 * ======================================================================= */

static bool tls_tcp_read_exact(uint8_t* dst, uint32_t len) {
    uint32_t got = 0;
    uint32_t idle_spins = 0;

    while (got != len) {
        if (tls_cfg.net_poll) tls_cfg.net_poll();
        uint32_t n = tls_cfg.tcp_recv(dst + got, len - got);
        if (n > 0) {
            got += n;
            idle_spins = 0;
        } else {
            /* Avbryt umiddelbart hvis underliggende TCP-forbindelse er lukket */
            if (tls_cfg.tcp_state && tls_cfg.tcp_state() == 0) return false;
            idle_spins++;
            if (idle_spins > tls_read_max_spins) return false;
            asm volatile ("hlt");
        }
    }
    return true;
}

static bool tls_send_record(uint8_t content_type, const uint8_t* payload, uint16_t len) {
    if (!tls_cfg.tcp_send || !tls_cfg.alloc || !tls_cfg.free) return false;

    /* Ukryptert record */
    if (!crypto_tx_active) {
        uint32_t total = TLS_RECORD_HDR_LEN + (uint32_t)len;
        uint8_t* frame = (uint8_t*)tls_cfg.alloc(total);
        if (!frame) return false;

        frame[0] = content_type;
        frame[1] = TLS_VER_MAJOR;
        frame[2] = TLS_VER_MINOR_12;
        frame[3] = (uint8_t)(len >> 8);
        frame[4] = (uint8_t)(len & 0xFFU);

        if (payload && len > 0) {
            tls_memcpy(frame + TLS_RECORD_HDR_LEN, payload, len);
        }

        bool ok = tls_cfg.tcp_send(frame, (uint16_t)total);
        tls_cfg.free(frame);
        return ok;
    }

    /* Kryptert TLS 1.3 Record */
    if (is_tls13) {
        uint16_t inner_len = (uint16_t)(len + 1U);
        uint16_t enc_len   = (uint16_t)(inner_len + TLS_GCM_TAG_LEN);
        uint32_t total     = TLS_RECORD_HDR_LEN + (uint32_t)enc_len;

        uint8_t* frame = (uint8_t*)tls_cfg.alloc(total);
        uint8_t* inner = (uint8_t*)tls_cfg.alloc(inner_len);
        if (!frame || !inner) {
            if (frame) tls_cfg.free(frame);
            if (inner) tls_cfg.free(inner);
            return false;
        }

        if (payload && len > 0) tls_memcpy(inner, payload, len);
        inner[len] = content_type;

        uint8_t nonce[TLS_GCM_IV_LEN];
        tls13_build_nonce(nonce, client_write_iv, tx_seq_num);

        frame[0] = TLS_CT_APPLICATION_DATA;
        frame[1] = TLS_VER_MAJOR;
        frame[2] = TLS_VER_MINOR_12;
        frame[3] = (uint8_t)(enc_len >> 8);
        frame[4] = (uint8_t)(enc_len & 0xFFU);

        tls_aes128_gcm_encrypt(client_write_key, nonce, frame, TLS_RECORD_HDR_LEN,
                               inner, inner_len,
                               frame + TLS_RECORD_HDR_LEN,
                               frame + TLS_RECORD_HDR_LEN + inner_len);

        tx_seq_num++;
        bool ok = tls_cfg.tcp_send(frame, (uint16_t)total);
        tls_cfg.free(inner);
        tls_cfg.free(frame);
        return ok;
    }

    /* Kryptert TLS 1.2 Record */
    uint16_t enc_payload_len = (uint16_t)(TLS12_EXPLICIT_IV_LEN + len + TLS_GCM_TAG_LEN);
    uint32_t total = TLS_RECORD_HDR_LEN + (uint32_t)enc_payload_len;
    uint8_t* frame = (uint8_t*)tls_cfg.alloc(total);
    if (!frame) return false;

    uint8_t explicit_iv[TLS12_EXPLICIT_IV_LEN];
    write_u64_be(explicit_iv, tx_seq_num);

    uint8_t nonce[TLS_GCM_IV_LEN];
    tls_memcpy(nonce, client_write_iv, TLS12_IMPLICIT_IV_LEN);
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
    tls_aes128_gcm_encrypt(client_write_key, nonce, aad, TLS12_AAD_LEN,
                           payload, len, frame + cipher_off, frame + cipher_off + len);

    tx_seq_num++;
    bool ok = tls_cfg.tcp_send(frame, (uint16_t)total);
    tls_cfg.free(frame);
    return ok;
}

static bool tls_recv_record(uint8_t* out_type, uint16_t* out_len) {
    uint8_t hdr[TLS_RECORD_HDR_LEN];
    if (!tls_tcp_read_exact(hdr, TLS_RECORD_HDR_LEN)) return false;

    uint8_t type = hdr[0];
    uint16_t raw_len = (uint16_t)(((uint16_t)hdr[3] << 8) | hdr[4]);
    if (raw_len > TLS_RX_BUF_CAP) return false;

    if (raw_len > 0U) {
        if (!tls_tcp_read_exact(rx_rec_buf, raw_len)) return false;
    }

    if (!crypto_rx_active) {
        *out_type = type;
        *out_len = raw_len;
        return true;
    }

    if (is_tls13 && type == TLS_CT_CHANGE_CIPHER_SPEC) {
        *out_type = type;
        *out_len = raw_len;
        return true;
    }

    /* Dekrypter TLS 1.3 Record */
    if (is_tls13) {
        const uint16_t min_tls13_rec = TLS_GCM_TAG_LEN + 1U;
        if (type != TLS_CT_APPLICATION_DATA || raw_len < min_tls13_rec) return false;
        uint16_t inner_len = (uint16_t)(raw_len - TLS_GCM_TAG_LEN);

        uint8_t nonce[TLS_GCM_IV_LEN];
        tls13_build_nonce(nonce, server_write_iv, rx_seq_num);

        if (tls_aes128_gcm_decrypt(server_write_key, nonce, hdr, TLS_RECORD_HDR_LEN,
                                   rx_rec_buf, inner_len,
                                   rx_rec_buf + inner_len,
                                   rx_rec_buf) != 0) {
            return false;
        }
        rx_seq_num++;

        uint32_t end = inner_len;
        while (end > 0U && rx_rec_buf[end - 1U] == 0x00U) {
            end--;
        }
        if (end == 0U) return false;

        *out_type = rx_rec_buf[end - 1U];
        *out_len  = (uint16_t)(end - 1U);
        return true;
    }

    /* Dekrypter TLS 1.2 Record */
    const uint16_t min_tls12_rec = TLS12_EXPLICIT_IV_LEN + TLS_GCM_TAG_LEN;
    if (raw_len < min_tls12_rec) return false;
    uint16_t plain_len = (uint16_t)(raw_len - min_tls12_rec);

    uint8_t nonce[TLS_GCM_IV_LEN];
    tls_memcpy(nonce, server_write_iv, TLS12_IMPLICIT_IV_LEN);
    tls_memcpy(nonce + TLS12_IMPLICIT_IV_LEN, rx_rec_buf, TLS12_EXPLICIT_IV_LEN);

    uint8_t aad[TLS12_AAD_LEN];
    write_u64_be(aad, rx_seq_num);
    aad[8]  = type;
    aad[9]  = TLS_VER_MAJOR;
    aad[10] = TLS_VER_MINOR_12;
    aad[11] = (uint8_t)(plain_len >> 8);
    aad[12] = (uint8_t)(plain_len & 0xFFU);

    if (tls_aes128_gcm_decrypt(server_write_key, nonce, aad, TLS12_AAD_LEN,
                               rx_rec_buf + TLS12_EXPLICIT_IV_LEN, plain_len,
                               rx_rec_buf + TLS12_EXPLICIT_IV_LEN + plain_len,
                               rx_rec_buf) != 0) {
        return false;
    }

    rx_seq_num++;
    *out_type = type;
    *out_len = plain_len;
    return true;
}

/* =======================================================================
 * FILE: LibSys/Tls/libtls.c (DEL 3/4)
 * DESCRIPTION: TLS 1.3 / 1.2 ClientHello og ServerHello-forhandling.
 * ======================================================================= */

static void write_u16_be(uint8_t* dst, uint16_t v) {
    dst[0] = (uint8_t)(v >> 8);
    dst[1] = (uint8_t)(v & 0xFFU);
}

static bool tls_send_client_hello(const char* hostname) {
    uint8_t msg[TLS_CLIENT_HELLO_BUF_SIZE];
    uint32_t pos = 0;

    uint32_t host_len = tls_strlen(hostname);
    if (host_len > TLS_MAX_SNI_HOST_LEN) host_len = TLS_MAX_SNI_HOST_LEN;

    tls_fill_random(client_priv_key, TLS_X25519_KEY_LEN);
    tls_x25519_public_key(client_pub_key, client_priv_key);

    msg[pos++] = TLS_HS_CLIENT_HELLO;
    uint32_t len_pos = pos;
    pos += 3U;

    msg[pos++] = TLS_VER_MAJOR;
    msg[pos++] = TLS_VER_MINOR_12;

    tls_fill_random(client_random, TLS_RANDOM_LEN);
    tls_memcpy(msg + pos, client_random, TLS_RANDOM_LEN);
    pos += TLS_RANDOM_LEN;

    tls_fill_random(legacy_session_id, TLS_SESSION_ID_LEN);
    msg[pos++] = TLS_SESSION_ID_LEN;
    tls_memcpy(msg + pos, legacy_session_id, TLS_SESSION_ID_LEN);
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

    /* Extension 3: EC Point Formats -> uncompressed */
    write_u16_be(msg + pos, TLS_EXT_EC_POINT_FORMATS); pos += 2U;
    write_u16_be(msg + pos, 2U); pos += 2U;
    msg[pos++] = 0x01U;
    msg[pos++] = 0x00U;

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
    write_u16_be(msg + pos, 0x0010U); pos += 2U;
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
    tls_memcpy(msg + pos, client_pub_key, TLS_X25519_KEY_LEN);
    pos += TLS_X25519_KEY_LEN;


    uint16_t ext_total = (uint16_t)(pos - ext_start);
    write_u16_be(msg + ext_len_pos, ext_total);

    uint32_t body_len = pos - TLS_HS_HDR_LEN;
    msg[len_pos]      = (uint8_t)((body_len >> 16) & 0xFFU);
    msg[len_pos + 1U] = (uint8_t)((body_len >> 8) & 0xFFU);
    msg[len_pos + 2U] = (uint8_t)(body_len & 0xFFU);

    transcript_append(msg, pos);
    return tls_send_record(TLS_CT_HANDSHAKE, msg, (uint16_t)pos);
}

static bool tls_parse_server_hello(const uint8_t* body, uint32_t hs_len) {
    const uint32_t min_sh_len = 2U + TLS_RANDOM_LEN + 1U + 3U;
    if (hs_len < min_sh_len) return false;
    tls_memcpy(server_random, body + 2U, TLS_RANDOM_LEN);

    uint8_t sid_len = body[2U + TLS_RANDOM_LEN];
    uint32_t off = 2U + TLS_RANDOM_LEN + 1U + (uint32_t)sid_len;
    if ((off + 3U) > hs_len) return false;

    negotiated_cipher = (uint16_t)(((uint16_t)body[off] << 8) | body[off + 1U]);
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
                    tls_memcpy(server_pub_key, body + off + 4U, TLS_X25519_KEY_LEN);
                    has_server_pub_key = true;
                }
            }
            off += ext_len;
        }
    }

    if (selected_ver == TLS_VER_13) {
        is_tls13 = true;
        return (negotiated_cipher == TLS13_CS_AES_128_GCM_SHA256 && has_server_pub_key);
    }

    is_tls13 = false;
    return (negotiated_cipher == TLS12_CS_ECDHE_RSA_AES128_GCM_SHA256 ||
            negotiated_cipher == TLS12_CS_ECDHE_ECDSA_AES128_GCM_SHA256);
}

/* =======================================================================
 * FILE: LibSys/Tls/libtls.c (DEL 4/4)
 * DESCRIPTION: TLS 1.3 Key Schedule, Encrypted Handshake og Public API.
 * ======================================================================= */

static bool tls13_complete_handshake(void) {
    uint8_t shared_secret[TLS_X25519_KEY_LEN];
    if (tls_x25519_shared_secret(shared_secret, client_priv_key, server_pub_key) != 0) {
        return false;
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
    tls_sha256(hs_transcript, hs_transcript_len, ch_sh_hash);

    tls_derive_secret(handshake_secret, "c hs traffic", ch_sh_hash, tls13_c_hs_secret);
    tls_derive_secret(handshake_secret, "s hs traffic", ch_sh_hash, tls13_s_hs_secret);

    uint8_t derived_hs[TLS_HASH_LEN];
    tls_derive_secret(handshake_secret, "derived", empty_hash, derived_hs);
    tls_hkdf_extract(derived_hs, TLS_HASH_LEN, zeros, TLS_HASH_LEN, tls13_master_secret);

    tls13_derive_traffic_keys(tls13_s_hs_secret, server_write_key, server_write_iv);
    crypto_rx_active = true;
    rx_seq_num = 0;

    uint8_t* hs_stream = (uint8_t*)tls_cfg.alloc(TLS_HS_STREAM_CAP);
    if (!hs_stream) return false;
    uint32_t stream_len = 0;
    bool got_server_finished = false;

    while (!got_server_finished) {
        uint8_t rec_type = 0;
        uint16_t rec_len = 0;
        if (!tls_recv_record(&rec_type, &rec_len)) {
            tls_cfg.free(hs_stream);
            return false;
        }
        if (rec_type == TLS_CT_CHANGE_CIPHER_SPEC) continue;
        if (rec_type != TLS_CT_HANDSHAKE || (stream_len + rec_len) > TLS_HS_STREAM_CAP) {
            tls_cfg.free(hs_stream);
            return false;
        }

        tls_memcpy(hs_stream + stream_len, rx_rec_buf, rec_len);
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
                    tls_cfg.free(hs_stream);
                    return false;
                }
                uint8_t fin_key[TLS_HASH_LEN];
                tls_hkdf_expand_label(tls13_s_hs_secret, "finished", NULL, 0, fin_key, TLS_HASH_LEN);

                uint8_t tr_hash[TLS_HASH_LEN];
                tls_sha256(hs_transcript, hs_transcript_len, tr_hash);

                uint8_t expected_verify[TLS_HASH_LEN];
                tls_hmac_sha256(fin_key, TLS_HASH_LEN, tr_hash, TLS_HASH_LEN, expected_verify);

                uint8_t diff = 0;
                for (uint32_t i = 0; i < TLS_HASH_LEN; i++) {
                    diff |= (uint8_t)(hs_stream[pos + TLS_HS_HDR_LEN + i] ^ expected_verify[i]);
                }
                if (diff != 0U) {
                    tls_cfg.free(hs_stream);
                    return false;
                }
                transcript_append(hs_stream + pos, TLS_HS_HDR_LEN + hs_len);
                got_server_finished = true;
            } else {
                if (hs_type == TLS_HS_CERTIFICATE_REQUEST) {
                    server_cert_requested = true;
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
    tls_cfg.free(hs_stream);

    uint8_t srv_fin_hash[TLS_HASH_LEN];
    tls_sha256(hs_transcript, hs_transcript_len, srv_fin_hash);
    tls_derive_secret(tls13_master_secret, "c ap traffic", srv_fin_hash, tls13_c_app_secret);
    tls_derive_secret(tls13_master_secret, "s ap traffic", srv_fin_hash, tls13_s_app_secret);

    uint8_t ccs = 0x01U;
    if (!tls_send_record(TLS_CT_CHANGE_CIPHER_SPEC, &ccs, 1U)) return false;

    tls13_derive_traffic_keys(tls13_c_hs_secret, client_write_key, client_write_iv);
    crypto_tx_active = true;
    tx_seq_num = 0;

    if (server_cert_requested) {
        uint8_t empty_cert[8] = { TLS_HS_CERTIFICATE, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x00 };
        transcript_append(empty_cert, sizeof(empty_cert));
        if (!tls_send_record(TLS_CT_HANDSHAKE, empty_cert, sizeof(empty_cert))) return false;
    }

    uint8_t c_fin_key[TLS_HASH_LEN];
    tls_hkdf_expand_label(tls13_c_hs_secret, "finished", NULL, 0, c_fin_key, TLS_HASH_LEN);

    uint8_t c_tr_hash[TLS_HASH_LEN];
    tls_sha256(hs_transcript, hs_transcript_len, c_tr_hash);

    uint8_t c_fin_msg[TLS_HS_HDR_LEN + TLS_HASH_LEN];
    c_fin_msg[0] = TLS_HS_FINISHED;
    c_fin_msg[1] = 0x00U;
    c_fin_msg[2] = 0x00U;
    c_fin_msg[3] = TLS_HASH_LEN;
    tls_hmac_sha256(c_fin_key, TLS_HASH_LEN, c_tr_hash, TLS_HASH_LEN, c_fin_msg + TLS_HS_HDR_LEN);

    if (!tls_send_record(TLS_CT_HANDSHAKE, c_fin_msg, sizeof(c_fin_msg))) return false;

    tls13_derive_traffic_keys(tls13_c_app_secret, client_write_key, client_write_iv);
    tls13_derive_traffic_keys(tls13_s_app_secret, server_write_key, server_write_iv);
    tx_seq_num = 0;
    rx_seq_num = 0;

    tls_state = TLS_STATE_ESTABLISHED;
    tls_read_max_spins = TLS_DATA_MAX_SPINS;
    return true;
}

static bool tls12_complete_handshake(uint32_t initial_pos, uint16_t initial_rec_len) {
    bool done = false;
    uint32_t pos = initial_pos;
    uint16_t rec_len = initial_rec_len;

    while (!done) {
        while ((pos + TLS_HS_HDR_LEN) <= rec_len) {
            uint8_t hs_type = rx_rec_buf[pos];
            uint32_t hs_len = ((uint32_t)rx_rec_buf[pos + 1U] << 16) |
                              ((uint32_t)rx_rec_buf[pos + 2U] << 8)  |
                              ((uint32_t)rx_rec_buf[pos + 3U]);
            if ((pos + TLS_HS_HDR_LEN + hs_len) > rec_len) return false;
            transcript_append(rx_rec_buf + pos, TLS_HS_HDR_LEN + hs_len);

            const uint8_t* body = rx_rec_buf + pos + TLS_HS_HDR_LEN;
            if (hs_type == TLS_HS_SERVER_KEY_EXCHANGE) {
                if (hs_len < 4U || body[0] != 0x03U ||
                    (((uint16_t)body[1] << 8) | body[2]) != TLS_NAMED_GROUP_X25519 ||
                    body[3] != TLS_X25519_KEY_LEN) {
                    return false;
                }
                tls_memcpy(server_pub_key, body + 4U, TLS_X25519_KEY_LEN);
                has_server_pub_key = true;
            } else if (hs_type == TLS_HS_CERTIFICATE_REQUEST) {
                server_cert_requested = true;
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
    if (!has_server_pub_key) return false;

    uint8_t pre_master[TLS_X25519_KEY_LEN];
    if (tls_x25519_shared_secret(pre_master, client_priv_key, server_pub_key) != 0) return false;

    uint8_t seed[TLS_RANDOM_LEN * 2U];
    tls_memcpy(seed, client_random, TLS_RANDOM_LEN);
    tls_memcpy(seed + TLS_RANDOM_LEN, server_random, TLS_RANDOM_LEN);
    tls_prf_sha256(pre_master, TLS_X25519_KEY_LEN, "master secret", seed, sizeof(seed),
                   master_secret, TLS12_MASTER_SECRET_LEN);

    tls_memcpy(seed, server_random, TLS_RANDOM_LEN);
    tls_memcpy(seed + TLS_RANDOM_LEN, client_random, TLS_RANDOM_LEN);
    uint8_t kb[TLS12_KEY_BLOCK_LEN];
    tls_prf_sha256(master_secret, TLS12_MASTER_SECRET_LEN, "key expansion", seed, sizeof(seed),
                   kb, sizeof(kb));
    tls_memcpy(client_write_key, kb, TLS_AES128_KEY_LEN);
    tls_memcpy(server_write_key, kb + TLS_AES128_KEY_LEN, TLS_AES128_KEY_LEN);
    tls_memcpy(client_write_iv,  kb + (TLS_AES128_KEY_LEN * 2U), TLS12_IMPLICIT_IV_LEN);
    tls_memcpy(server_write_iv,  kb + (TLS_AES128_KEY_LEN * 2U) + TLS12_IMPLICIT_IV_LEN, TLS12_IMPLICIT_IV_LEN);

    if (server_cert_requested) {
        uint8_t ec[7] = { TLS_HS_CERTIFICATE, 0, 0, 3, 0, 0, 0 };
        transcript_append(ec, sizeof(ec));
        if (!tls_send_record(TLS_CT_HANDSHAKE, ec, sizeof(ec))) return false;
    }

    uint8_t cke[TLS_HS_HDR_LEN + 1U + TLS_X25519_KEY_LEN] = {
        TLS_HS_CLIENT_KEY_EXCHANGE, 0, 0, 1U + TLS_X25519_KEY_LEN, TLS_X25519_KEY_LEN
    };
    tls_memcpy(cke + TLS_HS_HDR_LEN + 1U, client_pub_key, TLS_X25519_KEY_LEN);
    transcript_append(cke, sizeof(cke));
    if (!tls_send_record(TLS_CT_HANDSHAKE, cke, sizeof(cke))) return false;

    uint8_t ccs = 0x01U;
    if (!tls_send_record(TLS_CT_CHANGE_CIPHER_SPEC, &ccs, 1U)) return false;
    crypto_tx_active = true;
    tx_seq_num = 0;

    uint8_t hs_hash[TLS_HASH_LEN];
    uint8_t fin[TLS_HS_HDR_LEN + TLS12_VERIFY_DATA_LEN] = {
        TLS_HS_FINISHED, 0, 0, TLS12_VERIFY_DATA_LEN
    };
    tls_sha256(hs_transcript, hs_transcript_len, hs_hash);
    tls_prf_sha256(master_secret, TLS12_MASTER_SECRET_LEN, "client finished",
hs_hash, TLS_HASH_LEN, fin + TLS_HS_HDR_LEN, TLS12_VERIFY_DATA_LEN);
transcript_append(fin, sizeof(fin));
if (!tls_send_record(TLS_CT_HANDSHAKE, fin, sizeof(fin))) return false;
uint8_t st = 0;
uint16_t sl = 0;
if (!tls_recv_record(&st, &sl) || st != TLS_CT_CHANGE_CIPHER_SPEC) return false;
crypto_rx_active = true;
rx_seq_num = 0;
const uint16_t expected_fin_len = TLS_HS_HDR_LEN + TLS12_VERIFY_DATA_LEN;
if (!tls_recv_record(&st, &sl) || st != TLS_CT_HANDSHAKE || sl != expected_fin_len) return false;
tls_state = TLS_STATE_ESTABLISHED;
tls_read_max_spins = TLS_DATA_MAX_SPINS;
return true;
}
static bool libtls_init(const libtls_config_t* cfg) {
if (!cfg || !cfg->alloc || !cfg->free || !cfg->tcp_send || !cfg->tcp_recv) return false;
tls_cfg = *cfg;
uint32_t tsc_lo = 0, tsc_hi = 0;
asm volatile ("rdtsc" : "=a"(tsc_lo), "=d"(tsc_hi));
prng_state ^= (tsc_lo ^ tsc_hi ^ (uint32_t)(uintptr_t)cfg);
if (prng_state == 0U) prng_state = TLS_PRNG_SEED_DEFAULT;
if (!hs_transcript) hs_transcript = (uint8_t*)tls_cfg.alloc(TLS_TRANSCRIPT_CAP);
if (!rx_rec_buf)    rx_rec_buf    = (uint8_t*)tls_cfg.alloc(TLS_RX_BUF_CAP);
if (!rx_plain_buf)  rx_plain_buf  = (uint8_t*)tls_cfg.alloc(TLS_MAX_RECORD_PAYLOAD);
if (!hs_transcript || !rx_rec_buf || !rx_plain_buf) return false;
tls_state = TLS_STATE_INIT;
return true;
}
static bool libtls_connect(const char* hostname) {
if (!hs_transcript || !rx_rec_buf || !rx_plain_buf) return false;
is_tls13 = false;
crypto_tx_active = false;
crypto_rx_active = false;
server_cert_requested = false;
has_server_pub_key = false;
tx_seq_num = 0;
rx_seq_num = 0;
hs_transcript_len = 0;
rx_plain_len = 0;
rx_plain_off = 0;
tls_state = TLS_STATE_INIT;
tls_read_max_spins = TLS_HANDSHAKE_MAX_SPINS;
if (!tls_send_client_hello(hostname)) {
tls_state = TLS_STATE_ERROR;
return false;
}
uint8_t rec_type = 0;
uint16_t rec_len = 0;
if (!tls_recv_record(&rec_type, &rec_len)) {
tls_last_err = -101; /* TCP/Record read feilet pa ServerHello */
tls_state = TLS_STATE_ERROR;
return false;
}
if (rec_type == TLS_CT_ALERT && rec_len >= 2U) {
tls_last_err = -(200 + (int)rx_rec_buf[1]); /* Eksakt TLS Alert-kode fra server! */
tls_state = TLS_STATE_ERROR;
return false;
}
if (rec_type != TLS_CT_HANDSHAKE || rec_len < TLS_HS_HDR_LEN) {
tls_last_err = -(300 + (int)rec_type);
tls_state = TLS_STATE_ERROR;
return false;
}
uint8_t hs_type = rx_rec_buf[0];
uint32_t hs_len = ((uint32_t)rx_rec_buf[1] << 16) |
((uint32_t)rx_rec_buf[2] << 8)  |
((uint32_t)rx_rec_buf[3]);
if (hs_type != TLS_HS_SERVER_HELLO || (TLS_HS_HDR_LEN + hs_len) > rec_len) {
tls_state = TLS_STATE_ERROR;
return false;
}
transcript_append(rx_rec_buf, TLS_HS_HDR_LEN + hs_len);
if (!tls_parse_server_hello(rx_rec_buf + TLS_HS_HDR_LEN, hs_len)) {
tls_last_err = -401; /* ServerHello valgte ukjent cipher/gruppe eller HelloRetryRequest */
tls_state = TLS_STATE_ERROR;
return false;
}
bool ok = is_tls13
? tls13_complete_handshake()
: tls12_complete_handshake(TLS_HS_HDR_LEN + hs_len, rec_len);
if (!ok) { tls_last_err = -402; tls_state = TLS_STATE_ERROR; }
return ok;
}
static int32_t libtls_write(const uint8_t* data, uint32_t len) {
if (tls_state != TLS_STATE_ESTABLISHED || !data) return -1;
uint32_t sent = 0;
while (sent < len) {
uint32_t chunk = len - sent;
if (chunk > TLS_MAX_RECORD_PAYLOAD) chunk = TLS_MAX_RECORD_PAYLOAD;
if (!tls_send_record(TLS_CT_APPLICATION_DATA, data + sent, (uint16_t)chunk)) {
tls_state = TLS_STATE_ERROR;
return -1;
}
sent += chunk;
}
return (int32_t)sent;
}
static int32_t libtls_read(uint8_t* buffer, uint32_t max_len) {
if (tls_state != TLS_STATE_ESTABLISHED || !buffer || max_len == 0U) return -1;
if (rx_plain_off < rx_plain_len) {
uint32_t avail = rx_plain_len - rx_plain_off;
uint32_t to_copy = (max_len < avail) ? max_len : avail;
tls_memcpy(buffer, rx_plain_buf + rx_plain_off, to_copy);
rx_plain_off += to_copy;
return (int32_t)to_copy;
}
while (true) {
uint8_t rec_type = 0;
uint16_t rec_len = 0;
if (!tls_recv_record(&rec_type, &rec_len)) {
tls_state = TLS_STATE_INIT;
return 0;
}
if (rec_type == TLS_CT_HANDSHAKE) continue;
if (rec_type == TLS_CT_ALERT) {
tls_state = TLS_STATE_INIT;
return 0;
}
if (rec_type == TLS_CT_APPLICATION_DATA) {
if (rec_len == 0U) continue;
uint32_t to_copy = (max_len < (uint32_t)rec_len) ? max_len : (uint32_t)rec_len;
tls_memcpy(buffer, rx_rec_buf, to_copy);
if ((uint32_t)rec_len > to_copy) {
uint32_t rem = (uint32_t)rec_len - to_copy;
tls_memcpy(rx_plain_buf, rx_rec_buf + to_copy, rem);
rx_plain_len = rem;
rx_plain_off = 0U;
}
return (int32_t)to_copy;
}
}
}
static void libtls_close(void) {
if (tls_state == TLS_STATE_ESTABLISHED) {
uint8_t alert[2] = { TLS_ALERT_LEVEL_WARNING, TLS_ALERT_CLOSE_NOTIFY };
tls_send_record(TLS_CT_ALERT, alert, sizeof(alert));
}
tls_state = TLS_STATE_INIT;
crypto_tx_active = false;
crypto_rx_active = false;
tls_memset(master_secret, 0, sizeof(master_secret));
tls_memset(tls13_master_secret, 0, sizeof(tls13_master_secret));
tls_memset(client_write_key, 0, sizeof(client_write_key));
tls_memset(server_write_key, 0, sizeof(server_write_key));
}
static int libtls_get_state(void) {
return (tls_state == TLS_STATE_ERROR && tls_last_err < 0) ? tls_last_err : tls_state;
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


