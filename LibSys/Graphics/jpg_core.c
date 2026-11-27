/* =======================================================================
 * FILE: LibSys/Graphics/jpg_core.c
 * DESCRIPTION: Frittstående Baseline JPEG-dekoder for LIBIMG.ELF
 *              med Allocator-Injection.
 * ======================================================================= */
#include "img_decoders.h"

#define JPG_BLOCK_ELEMS 64
#define JPG_MAX_Y_BLKS  4
#define JPG_HUFF_MAXLEN 17
#define JPG_HUFF_SYMS   256
#define JPG_MAX_TABLES  4
#define JPG_COMP_Y      0
#define JPG_COMP_CB     1
#define JPG_COMP_CR     2
#define JPG_ROW_LEN     8

static const uint8_t jpg_zigzag[JPG_BLOCK_ELEMS] = {
    0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

typedef struct {
    uint8_t bits[JPG_HUFF_MAXLEN];
    uint8_t huffval[JPG_HUFF_SYMS];
    int32_t mincode[JPG_HUFF_MAXLEN];
    int32_t maxcode[JPG_HUFF_MAXLEN];
    int32_t valptr[JPG_HUFF_MAXLEN];
    bool    valid;
} jpg_huff_table_t;

typedef struct {
    uint8_t id;
    uint8_t h_samp;
    uint8_t v_samp;
    uint8_t quant_tbl;
    uint8_t dc_tbl;
    uint8_t ac_tbl;
    int32_t dc_pred;
} jpg_component_t;

typedef struct {
    const uint8_t*   data;
    uint32_t         size;
    uint32_t         pos;
    uint32_t         bit_buf;
    int32_t          bit_cnt;
    bool             marker_hit;

    uint16_t         quant[JPG_MAX_TABLES][JPG_BLOCK_ELEMS];
    jpg_huff_table_t dc_huff[JPG_MAX_TABLES];
    jpg_huff_table_t ac_huff[JPG_MAX_TABLES];
    jpg_component_t  comp[JPG_MAX_TABLES];
    uint8_t          num_comp;
    uint8_t          max_h;
    uint8_t          max_v;
    uint16_t         restart_interval;
} jpg_state_t;

static uint16_t read_u16_be(const uint8_t* p) {
    return ((uint16_t)(*p) << 8) | (uint16_t)(*(p + 1));
}

static uint8_t clamp_u8(int32_t v) {
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

static void local_memset(void* dst, uint8_t val, uint32_t len) {
    uint8_t* d = (uint8_t*)dst;
    for (uint32_t i = 0; i < len; i++) d[i] = val;
}

static void jpg_build_huff(jpg_huff_table_t* ht) {
    int32_t code = 0;
    int32_t k = 0;
    for (int i = 1; i <= 16; i++) {
        if (ht->bits[i] == 0) {
            ht->maxcode[i] = -1;
        } else {
            ht->valptr[i]  = k;
            ht->mincode[i] = code;
            k += ht->bits[i];
            code += ht->bits[i];
            ht->maxcode[i] = code - 1;
        }
        code <<= 1;
    }
    ht->valid = true;
}

static int32_t jpg_next_bit(jpg_state_t* st) {
    if (st->bit_cnt == 0) {
        if (st->pos >= st->size) { st->marker_hit = true; return 0; }
        uint8_t b = st->data[st->pos++];
        if (b == 0xFF) {
            if (st->pos >= st->size) { st->marker_hit = true; return 0; }
            uint8_t b2 = st->data[st->pos++];
            if (b2 != 0x00) {
                if (b2 >= 0xD0 && b2 <= 0xD7) return jpg_next_bit(st);
                st->pos -= 2;
                st->marker_hit = true;
                return 0;
            }
        }
        st->bit_buf = b;
        st->bit_cnt = 8;
    }
    st->bit_cnt--;
    return (int32_t)((st->bit_buf >> st->bit_cnt) & 1U);
}

static int32_t jpg_get_bits(jpg_state_t* st, int32_t n) {
    int32_t v = 0;
    for (int32_t i = 0; i < n; i++) v = (v << 1) | jpg_next_bit(st);
    return v;
}

static int32_t jpg_extend(int32_t v, int32_t t) {
    if (t == 0) return 0;
    int32_t vt = 1 << (t - 1);
    return (v < vt) ? (v - (1 << t) + 1) : v;
}

static int32_t jpg_huff_decode(jpg_state_t* st, const jpg_huff_table_t* ht) {
    if (!ht->valid) return 0;
    int32_t code = 0;
    for (int32_t i = 1; i <= 16; i++) {
        code = (code << 1) | jpg_next_bit(st);
        if (st->marker_hit) return 0;
        if (ht->maxcode[i] >= 0 && code <= ht->maxcode[i]) {
            int32_t idx = ht->valptr[i] + (code - ht->mincode[i]);
            return ht->huffval[idx & 0xFF];
        }
    }
    return 0;
}

static void jpg_idct_8x8(const int32_t* in, uint8_t* out) {
    int32_t tmp[JPG_BLOCK_ELEMS];

    const int32_t c1 = 1004, c2 = 946, c3 = 851, c4 = 724;
    const int32_t c5 = 569,  c6 = 392, c7 = 200;

    for (int x = 0; x < JPG_ROW_LEN; x++) {
        int32_t s0 = in[0 * JPG_ROW_LEN + x], s1 = in[1 * JPG_ROW_LEN + x];
        int32_t s2 = in[2 * JPG_ROW_LEN + x], s3 = in[3 * JPG_ROW_LEN + x];
        int32_t s4 = in[4 * JPG_ROW_LEN + x], s5 = in[5 * JPG_ROW_LEN + x];
        int32_t s6 = in[6 * JPG_ROW_LEN + x], s7 = in[7 * JPG_ROW_LEN + x];

        int32_t p0 = (s0 + s4) * c4;
        int32_t p1 = (s0 - s4) * c4;
        int32_t p2 = s2 * c6 - s6 * c2;
        int32_t p3 = s2 * c2 + s6 * c6;

        int32_t t0 = p0 + p3;
        int32_t t1 = p1 + p2;
        int32_t t2 = p1 - p2;
        int32_t t3 = p0 - p3;

        int32_t o0 = s1 * c1 + s3 * c3 + s5 * c5 + s7 * c7;
        int32_t o1 = s1 * c3 - s3 * c7 - s5 * c1 - s7 * c5;
        int32_t o2 = s1 * c5 - s3 * c1 + s5 * c7 + s7 * c3;
        int32_t o3 = s1 * c7 - s3 * c5 + s5 * c3 - s7 * c1;

        tmp[0 * JPG_ROW_LEN + x] = (t0 + o0) >> 11;
        tmp[1 * JPG_ROW_LEN + x] = (t1 + o1) >> 11;
        tmp[2 * JPG_ROW_LEN + x] = (t2 + o2) >> 11;
        tmp[3 * JPG_ROW_LEN + x] = (t3 + o3) >> 11;
        tmp[4 * JPG_ROW_LEN + x] = (t3 - o3) >> 11;
        tmp[5 * JPG_ROW_LEN + x] = (t2 - o2) >> 11;
        tmp[6 * JPG_ROW_LEN + x] = (t1 - o1) >> 11;
        tmp[7 * JPG_ROW_LEN + x] = (t0 - o0) >> 11;
    }

    for (int y = 0; y < JPG_ROW_LEN; y++) {
        int32_t s0 = tmp[y * JPG_ROW_LEN + 0], s1 = tmp[y * JPG_ROW_LEN + 1];
        int32_t s2 = tmp[y * JPG_ROW_LEN + 2], s3 = tmp[y * JPG_ROW_LEN + 3];
        int32_t s4 = tmp[y * JPG_ROW_LEN + 4], s5 = tmp[y * JPG_ROW_LEN + 5];
        int32_t s6 = tmp[y * JPG_ROW_LEN + 6], s7 = tmp[y * JPG_ROW_LEN + 7];

        int32_t p0 = (s0 + s4) * c4;
        int32_t p1 = (s0 - s4) * c4;
        int32_t p2 = s2 * c6 - s6 * c2;
        int32_t p3 = s2 * c2 + s6 * c6;

        int32_t t0 = p0 + p3;
        int32_t t1 = p1 + p2;
        int32_t t2 = p1 - p2;
        int32_t t3 = p0 - p3;

        int32_t o0 = s1 * c1 + s3 * c3 + s5 * c5 + s7 * c7;
        int32_t o1 = s1 * c3 - s3 * c7 - s5 * c1 - s7 * c5;
        int32_t o2 = s1 * c5 - s3 * c1 + s5 * c7 + s7 * c3;
        int32_t o3 = s1 * c7 - s3 * c5 + s5 * c3 - s7 * c1;

        out[y * JPG_ROW_LEN + 0] = clamp_u8(((t0 + o0) >> 12) + 128);
        out[y * JPG_ROW_LEN + 1] = clamp_u8(((t1 + o1) >> 12) + 128);
        out[y * JPG_ROW_LEN + 2] = clamp_u8(((t2 + o2) >> 12) + 128);
        out[y * JPG_ROW_LEN + 3] = clamp_u8(((t3 + o3) >> 12) + 128);
        out[y * JPG_ROW_LEN + 4] = clamp_u8(((t3 - o3) >> 12) + 128);
        out[y * JPG_ROW_LEN + 5] = clamp_u8(((t2 - o2) >> 12) + 128);
        out[y * JPG_ROW_LEN + 6] = clamp_u8(((t1 - o1) >> 12) + 128);
        out[y * JPG_ROW_LEN + 7] = clamp_u8(((t0 - o0) >> 12) + 128);
    }
}

static void jpg_decode_block(jpg_state_t* st, jpg_component_t* comp, uint8_t* out_block) {
    int32_t coeffs[JPG_BLOCK_ELEMS];
    for (int i = 0; i < JPG_BLOCK_ELEMS; i++) coeffs[i] = 0;

    const jpg_huff_table_t* dc_ht = &st->dc_huff[comp->dc_tbl & 3];
    const jpg_huff_table_t* ac_ht = &st->ac_huff[comp->ac_tbl & 3];
    const uint16_t* qt = st->quant[comp->quant_tbl & 3];

    int32_t t = jpg_huff_decode(st, dc_ht);
    if (st->marker_hit) { local_memset(out_block, 128, JPG_BLOCK_ELEMS); return; }
    int32_t diff = (t > 0) ? jpg_extend(jpg_get_bits(st, t), t) : 0;
    comp->dc_pred += diff;
    coeffs[0] = comp->dc_pred * (int32_t)qt[0];

    int k = 1;
    while (k < JPG_BLOCK_ELEMS) {
        int32_t rs = jpg_huff_decode(st, ac_ht);
        if (st->marker_hit) break;
        int32_t r = (rs >> 4) & 0x0F;
        int32_t s = rs & 0x0F;

        if (s == 0) {
            if (r == 15) k += 16;
            else break;
        } else {
            k += r;
            if (k >= JPG_BLOCK_ELEMS) break;
            int32_t val = jpg_extend(jpg_get_bits(st, s), s);
            coeffs[jpg_zigzag[k]] = val * (int32_t)qt[k];
            k++;
        }
    }

    jpg_idct_8x8(coeffs, out_block);
}

libimg_image_t* img_decode_jpg(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator) {
    if (!data || size < 4 || !allocator || !allocator->alloc || !allocator->free) return NULL;
    if (*(data + 0) != 0xFF || *(data + 1) != 0xD8) return NULL;

    jpg_state_t* st = (jpg_state_t*)allocator->alloc(sizeof(jpg_state_t));
    if (!st) return NULL;

    uint8_t* mcu_mem = (uint8_t*)allocator->alloc((JPG_MAX_Y_BLKS + 2) * JPG_BLOCK_ELEMS);
    if (!mcu_mem) {
        allocator->free(st);
        return NULL;
    }

    local_memset(st, 0, sizeof(jpg_state_t));
    st->data  = data;
    st->size  = size;
    st->pos   = 2;
    st->max_h = 1;
    st->max_v = 1;

    uint32_t img_w = 0, img_h = 0;
    bool sos_found = false;

    while (st->pos + 2 <= size && !sos_found) {
        if (data[st->pos] != 0xFF) { st->pos++; continue; }
        while (st->pos < size && data[st->pos] == 0xFF) st->pos++;
        if (st->pos >= size) break;

        uint8_t marker = data[st->pos++];
        if (marker == 0xD9) break;
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) continue;

        if (st->pos + 2 > size) break;
        uint16_t seg_len = read_u16_be(&data[st->pos]);
        if (seg_len < 2 || st->pos + seg_len > size) break;
        uint32_t seg_end = st->pos + seg_len;
        uint32_t p = st->pos + 2;

        if (marker == 0xDB) {
            while (p + 65 <= seg_end) {
                uint8_t info = data[p++];
                uint8_t prec = (info >> 4) & 0x0F;
                uint8_t id   = info & 0x0F;
                if (id >= JPG_MAX_TABLES) break;
                for (int i = 0; i < JPG_BLOCK_ELEMS; i++) {
                    if (prec == 0) st->quant[id][i] = data[p++];
                    else { st->quant[id][i] = read_u16_be(&data[p]); p += 2; }
                }
            }
        } else if (marker == 0xC4) {
            while (p + 17 <= seg_end) {
                uint8_t info = data[p++];
                uint8_t tc   = (info >> 4) & 0x0F;
                uint8_t th   = info & 0x0F;
                if (th >= JPG_MAX_TABLES) break;
                jpg_huff_table_t* ht = (tc == 0) ? &st->dc_huff[th] : &st->ac_huff[th];
                int32_t total = 0;
                for (int i = 1; i <= 16; i++) {
                    ht->bits[i] = data[p++];
                    total += ht->bits[i];
                }
                if (p + (uint32_t)total > seg_end || total > JPG_HUFF_SYMS) { sos_found = false; break; }
                for (int i = 0; i < total; i++) ht->huffval[i] = data[p++];
                jpg_build_huff(ht);
            }
        } else if (marker == 0xC0) {
            if (seg_len < 8) break;
            if (data[p++] != 8) break;
            img_h = read_u16_be(&data[p]); p += 2;
            img_w = read_u16_be(&data[p]); p += 2;
            st->num_comp = data[p++];
            if (st->num_comp == 0 || st->num_comp > JPG_MAX_TABLES) break;
            for (uint8_t c = 0; c < st->num_comp; c++) {
                st->comp[c].id        = data[p++];
                uint8_t hv            = data[p++];
                st->comp[c].h_samp    = (hv >> 4) & 0x0F;
                st->comp[c].v_samp    = hv & 0x0F;
                st->comp[c].quant_tbl = data[p++];
                if (st->comp[c].h_samp > st->max_h) st->max_h = st->comp[c].h_samp;
                if (st->comp[c].v_samp > st->max_v) st->max_v = st->comp[c].v_samp;
            }
        } else if (marker == 0xDD) {
            if (seg_len >= 4) st->restart_interval = read_u16_be(&data[p]);
        } else if (marker == 0xDA) {
            uint8_t ns = data[p++];
            for (uint8_t s = 0; s < ns; s++) {
                uint8_t cid   = data[p++];
                uint8_t td_ta = data[p++];
                for (uint8_t c = 0; c < st->num_comp; c++) {
                    if (st->comp[c].id == cid) {
                        st->comp[c].dc_tbl = (td_ta >> 4) & 0x0F;
                        st->comp[c].ac_tbl = td_ta & 0x0F;
                    }
                }
            }
            sos_found = true;
        }
        st->pos = seg_end;
    }
    if (!sos_found || img_w == 0 || img_h == 0) {
        allocator->free(mcu_mem);
        allocator->free(st);
        return NULL;
    }

    libimg_image_t* out_img = (libimg_image_t*)allocator->alloc(sizeof(libimg_image_t));
    uint32_t* pixels = (uint32_t*)allocator->alloc(img_w * img_h * sizeof(uint32_t));
    if (!out_img || !pixels) {
        if (pixels) allocator->free(pixels);
        if (out_img) allocator->free(out_img);
        allocator->free(mcu_mem);
        allocator->free(st);
        return NULL;
    }

    out_img->format = LIBIMG_FMT_JPG;
    out_img->width  = img_w;
    out_img->height = img_h;
    out_img->pixels = pixels;

    uint8_t* y_base   = mcu_mem;
    uint8_t* cb_block = &mcu_mem[JPG_MAX_Y_BLKS * JPG_BLOCK_ELEMS];
    uint8_t* cr_block = &mcu_mem[(JPG_MAX_Y_BLKS + 1) * JPG_BLOCK_ELEMS];
    local_memset(cb_block, 128, JPG_BLOCK_ELEMS);
    local_memset(cr_block, 128, JPG_BLOCK_ELEMS);

    uint32_t mcu_w  = (uint32_t)st->max_h * JPG_ROW_LEN;
    uint32_t mcu_h  = (uint32_t)st->max_v * JPG_ROW_LEN;
    uint32_t mcus_x = (img_w + mcu_w - 1) / mcu_w;
    uint32_t mcus_y = (img_h + mcu_h - 1) / mcu_h;
    uint32_t mcu_count = 0;

    for (uint32_t my = 0; my < mcus_y; my++) {
        for (uint32_t mx = 0; mx < mcus_x; mx++) {
            if (st->restart_interval > 0 && mcu_count > 0 && (mcu_count % st->restart_interval) == 0) {
                st->bit_cnt = 0;
                st->bit_buf = 0;
                for (uint8_t c = 0; c < st->num_comp; c++) st->comp[c].dc_pred = 0;
            }
            mcu_count++;

            uint8_t num_y = st->comp[JPG_COMP_Y].h_samp * st->comp[JPG_COMP_Y].v_samp;
            if (num_y > JPG_MAX_Y_BLKS) num_y = JPG_MAX_Y_BLKS;
            for (uint8_t b = 0; b < num_y; b++) {
                jpg_decode_block(st, &st->comp[JPG_COMP_Y], &y_base[b * JPG_BLOCK_ELEMS]);
            }

            if (st->num_comp >= 3) {
                jpg_decode_block(st, &st->comp[JPG_COMP_CB], cb_block);
                jpg_decode_block(st, &st->comp[JPG_COMP_CR], cr_block);
            }

            for (uint32_t py = 0; py < mcu_h; py++) {
                uint32_t dst_y = my * mcu_h + py;
                if (dst_y >= img_h) break;

                for (uint32_t px = 0; px < mcu_w; px++) {
                    uint32_t dst_x = mx * mcu_w + px;
                    if (dst_x >= img_w) break;

                    uint32_t bx    = px / JPG_ROW_LEN;
                    uint32_t by    = py / JPG_ROW_LEN;
                    uint32_t b_idx = by * st->comp[JPG_COMP_Y].h_samp + bx;
                    if (b_idx >= num_y) b_idx = 0;

                    uint32_t p_idx = (py % JPG_ROW_LEN) * JPG_ROW_LEN + (px % JPG_ROW_LEN);
                    int32_t y_val  = (int32_t)y_base[b_idx * JPG_BLOCK_ELEMS + p_idx];

                    uint32_t cb_x   = (px * st->comp[JPG_COMP_CB].h_samp) / st->max_h;
                    uint32_t cb_y   = (py * st->comp[JPG_COMP_CB].v_samp) / st->max_v;
                    uint32_t cb_idx = (cb_y % JPG_ROW_LEN) * JPG_ROW_LEN + (cb_x % JPG_ROW_LEN);

                    uint32_t cr_x   = (px * st->comp[JPG_COMP_CR].h_samp) / st->max_h;
                    uint32_t cr_y   = (py * st->comp[JPG_COMP_CR].v_samp) / st->max_v;
                    uint32_t cr_idx = (cr_y % JPG_ROW_LEN) * JPG_ROW_LEN + (cr_x % JPG_ROW_LEN);

                    int32_t cb = (st->num_comp >= 3) ? ((int32_t)cb_block[cb_idx] - 128) : 0;
                    int32_t cr = (st->num_comp >= 3) ? ((int32_t)cr_block[cr_idx] - 128) : 0;

                    int32_t r = y_val + ((359 * cr) >> 8);
                    int32_t g = y_val - ((88 * cb + 183 * cr) >> 8);
                    int32_t b = y_val + ((454 * cb) >> 8);

                    pixels[dst_y * img_w + dst_x] =
                    0xFF000000U |
                    ((uint32_t)clamp_u8(r) << 16) |
                    ((uint32_t)clamp_u8(g) << 8)  |
                    (uint32_t)clamp_u8(b);
                }
            }
        }
    }

    allocator->free(mcu_mem);
    allocator->free(st);
    return out_img;
}
