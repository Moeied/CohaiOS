#include <stdint.h>
#include <stddef.h>

#define SHA256_STATE_WORDS 8
#define SHA256_BLOCK_SIZE  64
#define SHA256_HASH_SIZE   32

typedef struct {
    uint32_t state[SHA256_STATE_WORDS];
    uint64_t bitlen;
    uint8_t  data[SHA256_BLOCK_SIZE];
    size_t   datalen;
} sha256_ctx_t;

#define ROTR(x, n)   (((x) >> (n)) | ((x) << (32 - (n))))
#define CH(x, y, z)  (((x) & (y)) ^ (~(x) & (z)))
#define MAJ(x, y, z) (((x) & (y)) ^ ((x) & (z)) ^ ((y) & (z)))
#define EP0(x)       (ROTR(x, 2) ^ ROTR(x, 13) ^ ROTR(x, 22))
#define EP1(x)       (ROTR(x, 6) ^ ROTR(x, 11) ^ ROTR(x, 25))
#define SIG0(x)      (ROTR(x, 7) ^ ROTR(x, 18) ^ ((x) >> 3))
#define SIG1(x)      (ROTR(x, 17) ^ ROTR(x, 19) ^ ((x) >> 10))

static const uint32_t k[SHA256_BLOCK_SIZE] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
};

static void sha256_transform(sha256_ctx_t *ctx, const uint8_t data[]) {
    uint32_t a, b, c, d, e, f, g, h, i, j, t1, t2;
    uint32_t m[SHA256_BLOCK_SIZE];

    for (i = 0, j = 0; i < 16; ++i, j += 4)
        m[i] = ((uint32_t)data[j] << 24) | ((uint32_t)data[j + 1] << 16) |
               ((uint32_t)data[j + 2] << 8) | ((uint32_t)data[j + 3]);
    for (; i < 64; ++i)
        m[i] = SIG1(m[i - 2]) + m[i - 7] + SIG0(m[i - 15]) + m[i - 16];

    a = ctx->state[0]; b = ctx->state[1]; c = ctx->state[2]; d = ctx->state[3];
    e = ctx->state[4]; f = ctx->state[5]; g = ctx->state[6]; h = ctx->state[7];

    for (i = 0; i < 64; ++i) {
        t1 = h + EP1(e) + CH(e, f, g) + k[i] + m[i];
        t2 = EP0(a) + MAJ(a, b, c);
        h = g; g = f; f = e; e = d + t1;
        d = c; c = b; b = a; a = t1 + t2;
    }

    ctx->state[0] += a; ctx->state[1] += b; ctx->state[2] += c; ctx->state[3] += d;
    ctx->state[4] += e; ctx->state[5] += f; ctx->state[6] += g; ctx->state[7] += h;
}

static void sha256_init(sha256_ctx_t *ctx) {
    ctx->datalen = 0;
    ctx->bitlen = 0;
    ctx->state[0] = 0x6a09e667; ctx->state[1] = 0xbb67ae85;
    ctx->state[2] = 0x3c6ef372; ctx->state[3] = 0xa54ff53a;
    ctx->state[4] = 0x510e527f; ctx->state[5] = 0x9b05688c;
    ctx->state[6] = 0x1f83d9ab; ctx->state[7] = 0x5be0cd19;
}

static void sha256_update(sha256_ctx_t *ctx, const uint8_t data[], size_t len) {
    for (size_t i = 0; i < len; ++i) {
        ctx->data[ctx->datalen] = data[i];
        ctx->datalen++;
        if (ctx->datalen == 64) {
            sha256_transform(ctx, ctx->data);
            ctx->bitlen += 512;
            ctx->datalen = 0;
        }
    }
}

static void sha256_final(sha256_ctx_t *ctx, uint8_t hash[SHA256_HASH_SIZE]) {
    uint32_t i = ctx->datalen;

    if (ctx->datalen < 56) {
        ctx->data[i++] = 0x80;
        while (i < 56) ctx->data[i++] = 0x00;
    } else {
        ctx->data[i++] = 0x80;
        while (i < 64) ctx->data[i++] = 0x00;
        sha256_transform(ctx, ctx->data);
        for (i = 0; i < 56; ++i) ctx->data[i] = 0x00;
    }

    ctx->bitlen += ctx->datalen * 8;
    ctx->data[63] = (uint8_t)(ctx->bitlen);
    ctx->data[62] = (uint8_t)(ctx->bitlen >> 8);
    ctx->data[61] = (uint8_t)(ctx->bitlen >> 16);
    ctx->data[60] = (uint8_t)(ctx->bitlen >> 24);
    ctx->data[59] = (uint8_t)(ctx->bitlen >> 32);
    ctx->data[58] = (uint8_t)(ctx->bitlen >> 40);
    ctx->data[57] = (uint8_t)(ctx->bitlen >> 48);
    ctx->data[56] = (uint8_t)(ctx->bitlen >> 56);
    sha256_transform(ctx, ctx->data);

    for (i = 0; i < 4; ++i) {
        hash[i]      = (ctx->state[0] >> (24 - i * 8)) & 0xff;
        hash[i + 4]  = (ctx->state[1] >> (24 - i * 8)) & 0xff;
        hash[i + 8]  = (ctx->state[2] >> (24 - i * 8)) & 0xff;
        hash[i + 12] = (ctx->state[3] >> (24 - i * 8)) & 0xff;
        hash[i + 16] = (ctx->state[4] >> (24 - i * 8)) & 0xff;
        hash[i + 20] = (ctx->state[5] >> (24 - i * 8)) & 0xff;
        hash[i + 24] = (ctx->state[6] >> (24 - i * 8)) & 0xff;
        hash[i + 28] = (ctx->state[7] >> (24 - i * 8)) & 0xff;
    }
}

static void mem_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
}

static void mem_zero(void *dst, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    for (size_t i = 0; i < n; ++i) d[i] = 0;
}

void tls_sha256(const uint8_t *data, size_t len, uint8_t out[SHA256_HASH_SIZE]) {
    sha256_ctx_t ctx;
    sha256_init(&ctx);
    if (len > 0 && data != NULL) {
        sha256_update(&ctx, data, len);
    }
    sha256_final(&ctx, out);
}

void tls_hmac_sha256(const uint8_t *key, size_t key_len,
                     const uint8_t *data, size_t data_len,
                     uint8_t out[SHA256_HASH_SIZE]) {
    uint8_t k_pad[SHA256_BLOCK_SIZE];
    uint8_t ipad[SHA256_BLOCK_SIZE];
    uint8_t opad[SHA256_BLOCK_SIZE];
    uint8_t inner_hash[SHA256_HASH_SIZE];
    sha256_ctx_t ctx;

    mem_zero(k_pad, 64);

    if (key_len > 64) {
        tls_sha256(key, key_len, k_pad);
    } else if (key_len > 0 && key != NULL) {
        mem_copy(k_pad, key, key_len);
    }

    for (size_t i = 0; i < 64; ++i) {
        ipad[i] = k_pad[i] ^ 0x36;
        opad[i] = k_pad[i] ^ 0x5c;
    }

    sha256_init(&ctx);
    sha256_update(&ctx, ipad, 64);
    if (data_len > 0 && data != NULL) {
        sha256_update(&ctx, data, data_len);
    }
    sha256_final(&ctx, inner_hash);

    sha256_init(&ctx);
    sha256_update(&ctx, opad, 64);
    sha256_update(&ctx, inner_hash, 32);
    sha256_final(&ctx, out);

    mem_zero(k_pad, sizeof(k_pad));
    mem_zero(ipad, sizeof(ipad));
    mem_zero(opad, sizeof(opad));
    mem_zero(inner_hash, sizeof(inner_hash));
}

void tls_prf_sha256(const uint8_t *secret, size_t secret_len,
                    const char *label,
                    const uint8_t *seed, size_t seed_len,
                    uint8_t *out, size_t out_len) {
    size_t label_len = 0;
    while (label && label[label_len] != '\0') {
        label_len++;
    }

    uint8_t a_cur[SHA256_HASH_SIZE];
    uint8_t a_next[SHA256_HASH_SIZE];
    uint8_t digest[SHA256_HASH_SIZE];
    uint8_t k_pad[SHA256_BLOCK_SIZE];
    uint8_t ipad[SHA256_BLOCK_SIZE];
    uint8_t opad[SHA256_BLOCK_SIZE];

    mem_zero(k_pad, 64);
    if (secret_len > 64) {
        tls_sha256(secret, secret_len, k_pad);
    } else if (secret_len > 0 && secret != NULL) {
        mem_copy(k_pad, secret, secret_len);
    }
    for (size_t i = 0; i < 64; ++i) {
        ipad[i] = k_pad[i] ^ 0x36;
        opad[i] = k_pad[i] ^ 0x5c;
    }

    sha256_ctx_t ctx;
    sha256_init(&ctx);
    sha256_update(&ctx, ipad, 64);
    if (label_len > 0) sha256_update(&ctx, (const uint8_t *)label, label_len);
    if (seed_len > 0 && seed != NULL) sha256_update(&ctx, seed, seed_len);
    sha256_final(&ctx, digest);

    sha256_init(&ctx);
    sha256_update(&ctx, opad, 64);
    sha256_update(&ctx, digest, 32);
    sha256_final(&ctx, a_cur);

    size_t offset = 0;
    while (offset < out_len) {
        sha256_init(&ctx);
        sha256_update(&ctx, ipad, 64);
        sha256_update(&ctx, a_cur, 32);
        if (label_len > 0) sha256_update(&ctx, (const uint8_t *)label, label_len);
        if (seed_len > 0 && seed != NULL) sha256_update(&ctx, seed, seed_len);
        sha256_final(&ctx, digest);

        sha256_init(&ctx);
        sha256_update(&ctx, opad, 64);
        sha256_update(&ctx, digest, 32);
        sha256_final(&ctx, digest);

        size_t to_copy = out_len - offset;
        if (to_copy > 32) to_copy = 32;
        mem_copy(out + offset, digest, to_copy);
        offset += to_copy;

        if (offset < out_len) {
            tls_hmac_sha256(secret, secret_len, a_cur, 32, a_next);
            mem_copy(a_cur, a_next, 32);
        }
    }

    mem_zero(k_pad, sizeof(k_pad));
    mem_zero(ipad, sizeof(ipad));
    mem_zero(opad, sizeof(opad));
    mem_zero(a_cur, sizeof(a_cur));
    mem_zero(a_next, sizeof(a_next));
    mem_zero(digest, sizeof(digest));
}

/* =========================================================================
 * TLS 1.3 HKDF (RFC 5869 & RFC 8446 Seksjon 7.1)
 * ========================================================================= */

/* HKDF-Extract(salt, ikm) -> prk (32 bytes) */
void tls_hkdf_extract(const uint8_t *salt, size_t salt_len,
                      const uint8_t *ikm, size_t ikm_len,
                      uint8_t prk[SHA256_HASH_SIZE]) {
    uint8_t zero_salt[SHA256_HASH_SIZE];
    if (salt == NULL || salt_len == 0) {
        mem_zero(zero_salt, SHA256_HASH_SIZE);
        salt = zero_salt;
        salt_len = SHA256_HASH_SIZE;
    }
    tls_hmac_sha256(salt, salt_len, ikm, ikm_len, prk);
}

/* HKDF-Expand-Label(Secret, Label, Context, Length) iht. RFC 8446 */
void tls_hkdf_expand_label(const uint8_t secret[SHA256_HASH_SIZE],
                           const char *label,
                           const uint8_t *context, size_t context_len,
                           uint8_t *out, size_t out_len) {
    size_t label_len = 0;
    while (label && label[label_len] != '\0') label_len++;

    /* HkdfLabel struktur:
     * uint16 length = out_len
     * opaque label<7..255> = "tls13 " + Label
     * opaque context<0..255> = Context
     */
    uint8_t hkdf_label[512];
    size_t pos = 0;

    hkdf_label[pos++] = (uint8_t)((out_len >> 8) & 0xFFU);
    hkdf_label[pos++] = (uint8_t)(out_len & 0xFFU);

    uint8_t full_label_len = (uint8_t)(6U + label_len);
    hkdf_label[pos++] = full_label_len;
    hkdf_label[pos++] = 't';
    hkdf_label[pos++] = 'l';
    hkdf_label[pos++] = 's';
    hkdf_label[pos++] = '1';
    hkdf_label[pos++] = '3';
    hkdf_label[pos++] = ' ';

    for (size_t i = 0; i < label_len && pos < sizeof(hkdf_label); i++) {
        hkdf_label[pos++] = (uint8_t)label[i];
    }

    hkdf_label[pos++] = (uint8_t)(context_len & 0xFFU);
    for (size_t i = 0; i < context_len && pos < sizeof(hkdf_label); i++) {
        hkdf_label[pos++] = context[i];
    }

    /* HKDF-Expand med counter T(1), T(2)... */
    uint8_t t_prev[SHA256_HASH_SIZE];
    uint8_t hmac_in[548];
    size_t offset = 0;
    uint8_t counter = 1;

    while (offset < out_len) {
        size_t in_pos = 0;
        if (counter > 1) {
            mem_copy(hmac_in, t_prev, SHA256_HASH_SIZE);
            in_pos += SHA256_HASH_SIZE;
        }
        mem_copy(hmac_in + in_pos, hkdf_label, pos);
        in_pos += pos;
        hmac_in[in_pos++] = counter;

        tls_hmac_sha256(secret, SHA256_HASH_SIZE, hmac_in, in_pos, t_prev);

        size_t to_copy = out_len - offset;
        if (to_copy > SHA256_HASH_SIZE) to_copy = SHA256_HASH_SIZE;
        mem_copy(out + offset, t_prev, to_copy);

        offset += to_copy;
        counter++;
    }

    mem_zero(t_prev, sizeof(t_prev));
}

/* Derive-Secret(Secret, Label, Transcript-Hash) */
void tls_derive_secret(const uint8_t secret[SHA256_HASH_SIZE],
                       const char *label,
                       const uint8_t transcript_hash[SHA256_HASH_SIZE],
                       uint8_t out[SHA256_HASH_SIZE]) {
    tls_hkdf_expand_label(secret, label, transcript_hash, SHA256_HASH_SIZE, out, SHA256_HASH_SIZE);
}


