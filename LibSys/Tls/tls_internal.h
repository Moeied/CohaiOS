/* =======================================================================
 * FILE: LibSys/Tls/tls_internal.h
 * DESCRIPTION: Intern tilstand, konstanter og deklarasjoner for TLS-motoren.
 * ======================================================================= */
#ifndef TLS_INTERNAL_H
#define TLS_INTERNAL_H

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
#define TLS_EXT_ALPN                            0x0010U
#define TLS_EXT_PSK_KEY_EXCHANGE_MODES          0x002DU
#define TLS_CURVE_TYPE_NAMED_CURVE              0x03U
#define TLS_SNI_NAME_TYPE_HOST                  0x00U
#define TLS_EC_POINT_FORMAT_UNCOMPRESSED        0x00U
#define TLS_PSK_DHE_KE                          0x01U
#define TLS_ALPN_HTTP11                         "http/1.1"
#define TLS_ALPN_HTTP11_LEN                     8U
#define TLS_DEFAULT_READ_TIMEOUT_TICKS          500ULL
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
#define TLS_TRANSCRIPT_CAP                      131072U
#define TLS_RX_BUF_CAP                          18432U
#define TLS_HS_STREAM_CAP                       131072U
#define TLS_CLIENT_HELLO_BUF_SIZE               640U
#define TLS_MAX_SNI_HOST_LEN                    240U

/* Timeout-konstanter */
#define TLS_HANDSHAKE_MAX_SPINS                 4000U
#define TLS_DATA_MAX_SPINS                      3000U

/* PRNG-konstanter */
#define TLS_PRNG_SEED_DEFAULT                   0x9E3779B9U
#define TLS_PRNG_SEED_FALLBACK                  0xA5A55A5AU

/* Alert-koder */
#define TLS_ALERT_LEVEL_WARNING                 1U
#define TLS_ALERT_CLOSE_NOTIFY                  0U

/* Delt tilstand for TLS-sesjonen */
typedef struct {
    libtls_config_t cfg;
    int             state;
    int             last_err;
    uint32_t        prng_state;

    bool            is_tls13;
    bool            crypto_tx_active;
    bool            crypto_rx_active;
    bool            server_cert_requested;
    bool            has_server_pub_key;

    uint8_t         client_random[TLS_RANDOM_LEN];
    uint8_t         server_random[TLS_RANDOM_LEN];
    uint8_t         legacy_session_id[TLS_SESSION_ID_LEN];
    uint16_t        negotiated_cipher;

    uint8_t         client_priv_key[TLS_X25519_KEY_LEN];
    uint8_t         client_pub_key[TLS_X25519_KEY_LEN];
    uint8_t         server_pub_key[TLS_X25519_KEY_LEN];

    uint8_t         master_secret[TLS12_MASTER_SECRET_LEN];
    uint8_t         client_write_key[TLS_AES128_KEY_LEN];
    uint8_t         server_write_key[TLS_AES128_KEY_LEN];
    uint8_t         client_write_iv[TLS_GCM_IV_LEN];
    uint8_t         server_write_iv[TLS_GCM_IV_LEN];

    uint8_t         tls13_master_secret[TLS_HASH_LEN];
    uint8_t         tls13_c_hs_secret[TLS_HASH_LEN];
    uint8_t         tls13_s_hs_secret[TLS_HASH_LEN];
    uint8_t         tls13_c_app_secret[TLS_HASH_LEN];
    uint8_t         tls13_s_app_secret[TLS_HASH_LEN];

    uint64_t        tx_seq_num;
    uint64_t        rx_seq_num;

    uint8_t*        hs_transcript;
    uint32_t        hs_transcript_len;

    uint8_t*        rx_rec_buf;
    uint8_t*        rx_plain_buf;
    uint32_t        rx_plain_len;
    uint32_t        rx_plain_off;

    uint32_t        read_max_spins;
} tls_context_t;

extern tls_context_t g_tls;

/* tls_utils.c */
uint32_t tls_rand32(void);
void     tls_fill_random(uint8_t* dst, uint32_t len);
void     tls_memset(void* dst, uint8_t val, uint32_t n);
void     tls_memcpy(void* dst, const void* src, uint32_t n);
uint32_t tls_strlen(const char* s);
void     write_u16_be(uint8_t* dst, uint16_t v);
void     write_u64_be(uint8_t out[8], uint64_t val);
void     transcript_append(const uint8_t* data, uint32_t len);
void     tls13_build_nonce(uint8_t nonce[TLS_GCM_IV_LEN], const uint8_t iv[TLS_GCM_IV_LEN], uint64_t seq);
void     tls13_derive_traffic_keys(const uint8_t secret[TLS_HASH_LEN], uint8_t key[TLS_AES128_KEY_LEN], uint8_t iv[TLS_GCM_IV_LEN]);

/* tls_record.c */
bool     tls_tcp_read_exact(uint8_t* dst, uint32_t len);
bool     tls_send_record(uint8_t content_type, const uint8_t* payload, uint16_t len);
bool     tls_recv_record(uint8_t* out_type, uint16_t* out_len);

/* tls_handshake.c */
bool     tls_send_client_hello(const char* hostname);
bool     tls_parse_server_hello(const uint8_t* body, uint32_t hs_len);
bool     tls13_complete_handshake(void);
bool     tls12_complete_handshake(uint32_t initial_pos, uint16_t initial_rec_len);

#endif /* TLS_INTERNAL_H */
