/* =======================================================================
 * FILE: LibSys/Tls/tls_utils.c
 * DESCRIPTION: Hjelpefunksjoner, PRNG, transcript og TLS 1.3 nøkkelutledning.
 * ======================================================================= */
#include "tls_internal.h"

uint32_t tls_rand32(void) {
    uint32_t x = g_tls.prng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_tls.prng_state = x ? x : TLS_PRNG_SEED_FALLBACK;
    return g_tls.prng_state;
}

void tls_fill_random(uint8_t* dst, uint32_t len) {
    for (uint32_t i = 0; i < len; i += 4U) {
        uint32_t r = tls_rand32();
        for (uint32_t b = 0; b < 4U && (i + b) < len; b++) {
            dst[i + b] = (uint8_t)((r >> (b * 8U)) & 0xFFU);
        }
    }
}

void tls_memset(void* dst, uint8_t val, uint32_t n) {
    uint8_t* d = (uint8_t*)dst;
    for (uint32_t i = 0; i < n; i++) d[i] = val;
}

void tls_memcpy(void* dst, const void* src, uint32_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = 0; i < n; i++) d[i] = s[i];
}

uint32_t tls_strlen(const char* s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

void write_u16_be(uint8_t* dst, uint16_t v) {
    dst[0] = (uint8_t)(v >> 8);
    dst[1] = (uint8_t)(v & 0xFFU);
}

void write_u64_be(uint8_t out[8], uint64_t val) {
    for (uint32_t i = 0; i < 8U; i++) {
        out[i] = (uint8_t)((val >> (56U - i * 8U)) & 0xFFU);
    }
}

void transcript_append(const uint8_t* data, uint32_t len) {
    if (!g_tls.hs_transcript || len == 0) return;
    if ((g_tls.hs_transcript_len + len) <= TLS_TRANSCRIPT_CAP) {
        tls_memcpy(g_tls.hs_transcript + g_tls.hs_transcript_len, data, len);
        g_tls.hs_transcript_len += len;
    }
}

void tls13_build_nonce(uint8_t nonce[TLS_GCM_IV_LEN],
                       const uint8_t iv[TLS_GCM_IV_LEN],
                       uint64_t seq) {
    tls_memcpy(nonce, iv, TLS_GCM_IV_LEN);
    uint8_t seq_bytes[8];
    write_u64_be(seq_bytes, seq);
    for (uint32_t i = 0; i < 8U; i++) {
        nonce[4U + i] ^= seq_bytes[i];
    }
}

void tls13_derive_traffic_keys(const uint8_t secret[TLS_HASH_LEN],
                               uint8_t key[TLS_AES128_KEY_LEN],
                               uint8_t iv[TLS_GCM_IV_LEN]) {
    tls_hkdf_expand_label(secret, "key", NULL, 0, key, TLS_AES128_KEY_LEN);
    tls_hkdf_expand_label(secret, "iv",  NULL, 0, iv,  TLS_GCM_IV_LEN);
}

