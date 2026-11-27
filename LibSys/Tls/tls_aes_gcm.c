#include <stdint.h>
#include <stddef.h>

#define AES128_KEY_SIZE   16
#define AES128_BLOCK_SIZE 16
#define AES128_ROUND_KEYS 176
#define GCM_IV_SIZE       12
#define GCM_TAG_SIZE      16

/* =========================================================================
 * 1. AES-128 Kjerne (FIPS 197)
 * ========================================================================= */

static const uint8_t sbox[256] = {
    0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,
    0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
    0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,
    0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
    0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,
    0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
    0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,
    0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
    0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,
    0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
    0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,
    0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
    0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,
    0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
    0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,
    0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16
};

static const uint8_t rcon[11] = {
    0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1b, 0x36
};

static uint8_t gmul2(uint8_t x) {
    return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0x00));
}

static void aes128_key_expansion(const uint8_t key[AES128_KEY_SIZE],
                                 uint8_t round_key[AES128_ROUND_KEYS]) {
    for (int i = 0; i < 16; ++i) {
        round_key[i] = key[i];
    }

    int bytes_generated = 16;
    int rcon_iter = 1;
    uint8_t temp[4];

    while (bytes_generated < AES128_ROUND_KEYS) {
        for (int i = 0; i < 4; ++i) {
            temp[i] = round_key[bytes_generated - 4 + i];
        }

        if ((bytes_generated % 16) == 0) {
            uint8_t t = temp[0];
            temp[0] = sbox[temp[1]] ^ rcon[rcon_iter++];
            temp[1] = sbox[temp[2]];
            temp[2] = sbox[temp[3]];
            temp[3] = sbox[t];
        }

        for (int i = 0; i < 4; ++i) {
            round_key[bytes_generated] = round_key[bytes_generated - 16] ^ temp[i];
            bytes_generated++;
        }
    }
}

static void aes128_add_round_key(uint8_t state[AES128_BLOCK_SIZE],
                                 const uint8_t *rk) {
    for (int i = 0; i < 16; ++i) {
        state[i] ^= rk[i];
    }
}

static void aes128_sub_bytes(uint8_t state[AES128_BLOCK_SIZE]) {
    for (int i = 0; i < 16; ++i) {
        state[i] = sbox[state[i]];
    }
}

static void aes128_shift_rows(uint8_t s[AES128_BLOCK_SIZE]) {
    uint8_t t;
    /* Rad 1: skift 1 til venstre */
    t = s[1]; s[1] = s[5]; s[5] = s[9]; s[9] = s[13]; s[13] = t;
    /* Rad 2: skift 2 til venstre */
    t = s[2]; s[2] = s[10]; s[10] = t;
    t = s[6]; s[6] = s[14]; s[14] = t;
    /* Rad 3: skift 3 til venstre */
    t = s[15]; s[15] = s[11]; s[11] = s[7]; s[7] = s[3]; s[3] = t;
}

static void aes128_mix_columns(uint8_t s[AES128_BLOCK_SIZE]) {
    for (int c = 0; c < 4; ++c) {
        int i = c * 4;
        uint8_t a0 = s[i], a1 = s[i + 1], a2 = s[i + 2], a3 = s[i + 3];
        uint8_t xr = a0 ^ a1 ^ a2 ^ a3;
        s[i]     = a0 ^ xr ^ gmul2(a0 ^ a1);
        s[i + 1] = a1 ^ xr ^ gmul2(a1 ^ a2);
        s[i + 2] = a2 ^ xr ^ gmul2(a2 ^ a3);
        s[i + 3] = a3 ^ xr ^ gmul2(a3 ^ a0);
    }
}

static void aes128_encrypt_block(const uint8_t round_key[AES128_ROUND_KEYS],
                                 const uint8_t in[AES128_BLOCK_SIZE],
                                 uint8_t out[AES128_BLOCK_SIZE]) {
    uint8_t state[AES128_BLOCK_SIZE];
    for (int i = 0; i < 16; ++i) state[i] = in[i];

    aes128_add_round_key(state, round_key);

    for (int round = 1; round < 10; ++round) {
        aes128_sub_bytes(state);
        aes128_shift_rows(state);
        aes128_mix_columns(state);
        aes128_add_round_key(state, round_key + (round * 16));
    }

    aes128_sub_bytes(state);
    aes128_shift_rows(state);
    aes128_add_round_key(state, round_key + 160);

    for (int i = 0; i < 16; ++i) out[i] = state[i];
}

/* =========================================================================
 * 2. GHASH (GF(2^128) Multiplikasjon) & GCTR (NIST SP 800-38D)
 * ========================================================================= */

static void xor_block(uint8_t dst[AES128_BLOCK_SIZE],
                      const uint8_t src[AES128_BLOCK_SIZE]) {
    for (int i = 0; i < 16; ++i) {
        dst[i] ^= src[i];
    }
}

/* Multiplikasjon i GF(2^128) med reduksjonspolynom x^128 + x^7 + x^2 + x + 1 */
static void gf128_mul(uint8_t x[AES128_BLOCK_SIZE],
                      const uint8_t y[AES128_BLOCK_SIZE]) {
    uint8_t z[AES128_BLOCK_SIZE];
    uint8_t v[AES128_BLOCK_SIZE];

    for (int i = 0; i < 16; ++i) {
        z[i] = 0;
        v[i] = y[i];
    }

    for (int i = 0; i < 128; ++i) {
        uint8_t bit = (x[i >> 3] >> (7 - (i & 7))) & 1;
        if (bit) {
            xor_block(z, v);
        }

        uint8_t lsb = v[15] & 1;
        for (int j = 15; j > 0; --j) {
            v[j] = (uint8_t)((v[j] >> 1) | ((v[j - 1] & 1) << 7));
        }
        v[0] >>= 1;
        if (lsb) {
            v[0] ^= 0xe1;
        }
    }

    for (int i = 0; i < 16; ++i) {
        x[i] = z[i];
    }
}

static void ghash_update_bytes(uint8_t tag[AES128_BLOCK_SIZE],
                               const uint8_t h[AES128_BLOCK_SIZE],
                               const uint8_t *data, size_t len) {
    size_t offset = 0;
    uint8_t block[AES128_BLOCK_SIZE];

    while (offset < len) {
        size_t chunk = len - offset;
        if (chunk > 16) chunk = 16;

        for (size_t i = 0; i < 16; ++i) {
            block[i] = (i < chunk) ? data[offset + i] : 0x00;
        }
        xor_block(tag, block);
        gf128_mul(tag, h);
        offset += chunk;
    }
}

static void inc32(uint8_t counter_block[AES128_BLOCK_SIZE]) {
    uint32_t c = ((uint32_t)counter_block[12] << 24) |
                 ((uint32_t)counter_block[13] << 16) |
                 ((uint32_t)counter_block[14] << 8)  |
                 ((uint32_t)counter_block[15]);
    c++;
    counter_block[12] = (uint8_t)(c >> 24);
    counter_block[13] = (uint8_t)(c >> 16);
    counter_block[14] = (uint8_t)(c >> 8);
    counter_block[15] = (uint8_t)(c);
}

static void gctr(const uint8_t round_key[AES128_ROUND_KEYS],
                 const uint8_t icb[AES128_BLOCK_SIZE],
                 const uint8_t *in, size_t len, uint8_t *out) {
    if (len == 0 || in == NULL || out == NULL) return;

    uint8_t cb[AES128_BLOCK_SIZE];
    uint8_t keystream[AES128_BLOCK_SIZE];
    for (int i = 0; i < 16; ++i) cb[i] = icb[i];

    size_t offset = 0;
    while (offset < len) {
        aes128_encrypt_block(round_key, cb, keystream);
        size_t chunk = len - offset;
        if (chunk > 16) chunk = 16;

        for (size_t i = 0; i < chunk; ++i) {
            out[offset + i] = in[offset + i] ^ keystream[i];
        }
        inc32(cb);
        offset += chunk;
    }
}

static void compute_ghash(const uint8_t h[AES128_BLOCK_SIZE],
                          const uint8_t *aad, size_t aad_len,
                          const uint8_t *cipher, size_t cipher_len,
                          uint8_t out_s[AES128_BLOCK_SIZE]) {
    for (int i = 0; i < 16; ++i) out_s[i] = 0;

    if (aad != NULL && aad_len > 0) {
        ghash_update_bytes(out_s, h, aad, aad_len);
    }
    if (cipher != NULL && cipher_len > 0) {
        ghash_update_bytes(out_s, h, cipher, cipher_len);
    }

    uint64_t aad_bits = (uint64_t)aad_len * 8ULL;
    uint64_t cip_bits = (uint64_t)cipher_len * 8ULL;
    uint8_t len_block[AES128_BLOCK_SIZE];

    for (int i = 0; i < 8; ++i) {
        len_block[i]     = (uint8_t)(aad_bits >> (56 - i * 8));
        len_block[i + 8] = (uint8_t)(cip_bits >> (56 - i * 8));
    }

    xor_block(out_s, len_block);
    gf128_mul(out_s, h);
}

/* =========================================================================
 * 3. Offentlig TLS-API for AES-128-GCM
 * ========================================================================= */

/* Krypterer plaintext -> ciphertext og genererer 16-bytes autentiseringstagg.
 * Støtter også in-place kryptering (ciphertext == plaintext). */
void tls_aes128_gcm_encrypt(const uint8_t key[AES128_KEY_SIZE],
                            const uint8_t iv[GCM_IV_SIZE],
                            const uint8_t *aad, size_t aad_len,
                            const uint8_t *plaintext, size_t len,
                            uint8_t *ciphertext,
                            uint8_t tag[GCM_TAG_SIZE]) {
    uint8_t round_key[AES128_ROUND_KEYS];
    uint8_t zero_block[AES128_BLOCK_SIZE];
    uint8_t h[AES128_BLOCK_SIZE];
    uint8_t j0[AES128_BLOCK_SIZE];
    uint8_t icb[AES128_BLOCK_SIZE];
    uint8_t s[AES128_BLOCK_SIZE];

    for (int i = 0; i < 16; ++i) zero_block[i] = 0;

    aes128_key_expansion(key, round_key);
    aes128_encrypt_block(round_key, zero_block, h);

    for (int i = 0; i < 12; ++i) j0[i] = iv[i];
    j0[12] = 0x00; j0[13] = 0x00; j0[14] = 0x00; j0[15] = 0x01;

    for (int i = 0; i < 16; ++i) icb[i] = j0[i];
    inc32(icb);

    gctr(round_key, icb, plaintext, len, ciphertext);
    compute_ghash(h, aad, aad_len, ciphertext, len, s);
gctr(round_key, j0, s, GCM_TAG_SIZE, tag);
}
/* Verifiserer 16-bytes tagg i konstant tid og dekrypterer ciphertext -> plaintext.
• Returnerer 0 ved gyldig tagg, eller -1 ved autentiseringsfeil (nullstiller plaintext). */
int tls_aes128_gcm_decrypt(const uint8_t key[AES128_KEY_SIZE],
const uint8_t iv[GCM_IV_SIZE],
const uint8_t *aad, size_t aad_len,
const uint8_t *ciphertext, size_t len,
const uint8_t tag[GCM_TAG_SIZE],
uint8_t *plaintext) {
uint8_t round_key[AES128_ROUND_KEYS];
uint8_t zero_block[AES128_BLOCK_SIZE];
uint8_t h[AES128_BLOCK_SIZE];
uint8_t j0[AES128_BLOCK_SIZE];
uint8_t icb[AES128_BLOCK_SIZE];
uint8_t s[AES128_BLOCK_SIZE];
uint8_t expected_tag[GCM_TAG_SIZE];for (int i = 0; i < 16; ++i) zero_block[i] = 0;aes128_key_expansion(key, round_key);
aes128_encrypt_block(round_key, zero_block, h);for (int i = 0; i < 12; ++i) j0[i] = iv[i];
j0[12] = 0x00; j0[13] = 0x00; j0[14] = 0x00; j0[15] = 0x01;compute_ghash(h, aad, aad_len, ciphertext, len, s);
gctr(round_key, j0, s, GCM_TAG_SIZE, expected_tag);/* Konstant-tid sammenligning av tagg (RFC 5116 / NIST SP 800-38D) */
uint8_t diff = 0;
for (int i = 0; i < GCM_TAG_SIZE; ++i) {
diff |= (uint8_t)(expected_tag[i] ^ tag[i]);
}
if (diff != 0) {
if (plaintext != NULL && len > 0) {
for (size_t i = 0; i < len; ++i) plaintext[i] = 0;
}
return -1;
}for (int i = 0; i < 16; ++i) icb[i] = j0[i];
inc32(icb);
gctr(round_key, icb, ciphertext, len, plaintext);return 0;
}
