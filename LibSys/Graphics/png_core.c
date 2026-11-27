/* =======================================================================
 * FILE: LibSys/Graphics/png_core.c
 * DESCRIPTION: Frittstående, standardkompatibel PNG- og DEFLATE-dekoder
 *              for LIBIMG.ELF med 100 % dynamisk Allocator-Injection.
 *              Støtter zlib/DEFLATE (uncompressed, fixed & dynamic Huffman),
 *              alle 5 PNG-filtre og alle standard fargetyper/bitdybder.
 * ======================================================================= */
#include "img_decoders.h"

static void png_memset(void* dst, uint8_t val, uint32_t len) {
    uint8_t* d = (uint8_t*)dst;
    for (uint32_t i = 0; i < len; i++) d[i] = val;
}

static void png_memcpy(void* dst, const void* src, uint32_t len) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    for (uint32_t i = 0; i < len; i++) d[i] = s[i];
}

static uint32_t read_be32(const uint8_t* p) {
    return ((uint32_t)(*p) << 24) |
    ((uint32_t)(*(p + 1)) << 16) |
    ((uint32_t)(*(p + 2)) << 8)  |
    ((uint32_t)(*(p + 3)));
}

typedef struct {
    const uint8_t* data;
    uint32_t       size;
    uint32_t       byte_pos;
    uint32_t       bit_buf;
    uint32_t       bit_cnt;
    bool           error;
} bit_reader_t;

static void br_init(bit_reader_t* br, const uint8_t* data, uint32_t size) {
    br->data     = data;
    br->size     = size;
    br->byte_pos = 0;
    br->bit_buf  = 0;
    br->bit_cnt  = 0;
    br->error    = false;
}

static uint32_t br_read_bits(bit_reader_t* br, uint32_t n) {
    while (br->bit_cnt < n) {
        if (br->byte_pos >= br->size) {
            br->error = true;
            return 0;
        }
        br->bit_buf |= ((uint32_t)br->data[br->byte_pos++]) << br->bit_cnt;
        br->bit_cnt += 8;
    }
    uint32_t val = br->bit_buf & ((1U << n) - 1U);
    br->bit_buf >>= n;
    br->bit_cnt -= n;
    return val;
}

static void br_align_byte(bit_reader_t* br) {
    uint32_t skip = br->bit_cnt & 7U;
    br->bit_buf >>= skip;
    br->bit_cnt -= skip;
}

#define HUFF_MAX_BITS 15
#define HUFF_MAX_SYMS 288

typedef struct {
    uint16_t counts[HUFF_MAX_BITS + 1];
    uint16_t symbols[HUFF_MAX_SYMS];
    uint16_t max_sym;
} huff_tree_t;

static bool huff_build(huff_tree_t* tree, const uint8_t* lengths, uint32_t num_syms) {
    if (num_syms > HUFF_MAX_SYMS) return false;
    tree->max_sym = (uint16_t)num_syms;

    for (uint32_t i = 0; i <= HUFF_MAX_BITS; i++) tree->counts[i] = 0;
    for (uint32_t i = 0; i < num_syms; i++) {
        if (lengths[i] > HUFF_MAX_BITS) return false;
        tree->counts[lengths[i]]++;
    }
    tree->counts[0 + 0] = 0;

    uint16_t offsets[HUFF_MAX_BITS + 1];
    uint16_t sum = 0;
    for (uint32_t bits = 1; bits <= HUFF_MAX_BITS; bits++) {
        offsets[bits] = sum;
        sum += tree->counts[bits];
    }
    if (sum > HUFF_MAX_SYMS) return false;

    for (uint32_t i = 0; i < num_syms; i++) {
        uint8_t len = lengths[i];
        if (len != 0) {
            tree->symbols[offsets[len]++] = (uint16_t)i;
        }
    }
    return true;
}

static int32_t huff_decode(bit_reader_t* br, const huff_tree_t* tree) {
    int32_t code = 0;
    int32_t first = 0;
    int32_t index = 0;

    for (uint32_t bits = 1; bits <= HUFF_MAX_BITS; bits++) {
        code |= (int32_t)br_read_bits(br, 1);
        if (br->error) return -1;

        int32_t count = (int32_t)tree->counts[bits];
        if (code - count < first) {
            return (int32_t)tree->symbols[index + (code - first)];
        }
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
    }
    br->error = true;
    return -1;
}

static bool inflate_block_codes(bit_reader_t* br,
                                const huff_tree_t* lit_tree,
                                const huff_tree_t* dist_tree,
                                uint8_t* out_buf,
                                uint32_t out_cap,
                                uint32_t* out_pos) {
    static const uint16_t len_base[] = {
        3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31,
        35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258
    };
    static const uint8_t len_extra[] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2,
        3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0
    };
    static const uint16_t dist_base[] = {
        1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193,
        257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145,
        8193, 12289, 16385, 24577
    };
    static const uint8_t dist_extra[] = {
        0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6,
        7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13
    };

    while (true) {
        int32_t sym = huff_decode(br, lit_tree);
        if (sym < 0 || br->error) return false;

        if (sym < 256) {
            if (*out_pos >= out_cap) return false;
            out_buf[(*out_pos)++] = (uint8_t)sym;
        } else if (sym == 256) {
            return true;
        } else {
            uint32_t l_idx = (uint32_t)(sym - 257);
            if (l_idx >= 29) return false;
            uint32_t length = len_base[l_idx] + br_read_bits(br, len_extra[l_idx]);

            int32_t d_sym = huff_decode(br, dist_tree);
            if (d_sym < 0 || d_sym >= 30 || br->error) return false;
            uint32_t distance = dist_base[d_sym] + br_read_bits(br, dist_extra[d_sym]);
            if (br->error) return false;

            if (distance == 0 || distance > *out_pos) return false;
            if (*out_pos + length > out_cap) return false;

            for (uint32_t i = 0; i < length; i++) {
                out_buf[*out_pos] = out_buf[*out_pos - distance];
                (*out_pos)++;
            }
        }
    }
}

static bool zlib_decompress(const uint8_t* src, uint32_t src_len,
                            uint8_t* dst, uint32_t dst_cap, uint32_t* out_written) {
    if (!src || src_len < 6 || !dst) return false;

    uint8_t cmf = *src;
    uint8_t flg = *(src + 1);
    if ((cmf & 0x0F) != 8) return false;
    if ((((uint32_t)cmf << 8) | flg) % 31 != 0) return false;

    uint32_t header_skip = 2;
    if (flg & 0x20) {
        if (src_len < 10) return false;
        header_skip += 4;
    }

    bit_reader_t br;
    br_init(&br, src + header_skip, src_len - header_skip);

    uint32_t pos = 0;
    uint32_t bfinal = 0;

    while (!bfinal) {
        bfinal = br_read_bits(&br, 1);
        uint32_t btype = br_read_bits(&br, 2);
        if (br.error) return false;

        if (btype == 0) {
            br_align_byte(&br);
            if (br.byte_pos + 4 > br.size) return false;
            uint16_t len  = (uint16_t)br.data[br.byte_pos] | ((uint16_t)br.data[br.byte_pos + 1] << 8);
            uint16_t nlen = (uint16_t)br.data[br.byte_pos + 2] | ((uint16_t)br.data[br.byte_pos + 3] << 8);
            br.byte_pos += 4;

            if ((uint16_t)~len != nlen) return false;
            if (br.byte_pos + len > br.size) return false;
            if (pos + len > dst_cap) return false;

            png_memcpy(dst + pos, br.data + br.byte_pos, len);
            br.byte_pos += len;
            pos += len;
        } else if (btype == 1) {
            uint8_t lit_lens[256 + 32];
            uint8_t dist_lens[16 + 16];
            for (uint32_t i = 0; i <= 143; i++) lit_lens[i] = 8;
            for (uint32_t i = 144; i <= 255; i++) lit_lens[i] = 9;
            for (uint32_t i = 256; i <= 279; i++) lit_lens[i] = 7;
            for (uint32_t i = 280; i <= 287; i++) lit_lens[i] = 8;
            for (uint32_t i = 0; i < 32; i++) dist_lens[i] = 5;

            huff_tree_t lit_tree, dist_tree;
            if (!huff_build(&lit_tree, lit_lens, 288)) return false;
            if (!huff_build(&dist_tree, dist_lens, 32)) return false;

            if (!inflate_block_codes(&br, &lit_tree, &dist_tree, dst, dst_cap, &pos)) return false;
        } else if (btype == 2) {
            static const uint8_t cl_order[] = {
                16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15
            };

            uint32_t hlit  = br_read_bits(&br, 5) + 257;
            uint32_t hdist = br_read_bits(&br, 5) + 1;
            uint32_t hclen = br_read_bits(&br, 4) + 4;
            if (br.error || hlit > 286 || hdist > 30) return false;

            uint8_t cl_lens[10 + 9];
            png_memset(cl_lens, 0, sizeof(cl_lens));
            for (uint32_t i = 0; i < hclen; i++) {
                cl_lens[cl_order[i]] = (uint8_t)br_read_bits(&br, 3);
            }
            if (br.error) return false;

            huff_tree_t cl_tree;
            if (!huff_build(&cl_tree, cl_lens, 19)) return false;

            uint8_t all_lens[286 + 30];
            uint32_t total_codes = hlit + hdist;
            uint32_t idx = 0;

            while (idx < total_codes) {
                int32_t sym = huff_decode(&br, &cl_tree);
                if (sym < 0 || br.error) return false;

                if (sym < 16) {
                    all_lens[idx++] = (uint8_t)sym;
                } else if (sym == 16) {
                    if (idx == 0) return false;
                    uint32_t rep = br_read_bits(&br, 2) + 3;
                    uint8_t prev = all_lens[idx - 1];
                    if (idx + rep > total_codes) return false;
                    for (uint32_t r = 0; r < rep; r++) all_lens[idx++] = prev;
                } else if (sym == 17) {
                    uint32_t rep = br_read_bits(&br, 3) + 3;
                    if (idx + rep > total_codes) return false;
                    for (uint32_t r = 0; r < rep; r++) all_lens[idx++] = 0;
                } else if (sym == 18) {
                    uint32_t rep = br_read_bits(&br, 7) + 11;
                    if (idx + rep > total_codes) return false;
                    for (uint32_t r = 0; r < rep; r++) all_lens[idx++] = 0;
                } else {
                    return false;
                }
            }

            huff_tree_t lit_tree, dist_tree;
            if (!huff_build(&lit_tree, all_lens, hlit)) return false;
            if (!huff_build(&dist_tree, all_lens + hlit, hdist)) return false;

            if (!inflate_block_codes(&br, &lit_tree, &dist_tree, dst, dst_cap, &pos)) return false;
        } else {
            return false;
        }
    }

    if (out_written) *out_written = pos;
    return true;
}

static uint8_t paeth_predictor(int32_t a, int32_t b, int32_t c) {
    int32_t p  = a + b - c;
    int32_t pa = (p >= a) ? (p - a) : (a - p);
    int32_t pb = (p >= b) ? (p - b) : (b - p);
    int32_t pc = (p >= c) ? (p - c) : (c - p);

    if (pa <= pb && pa <= pc) return (uint8_t)a;
    if (pb <= pc) return (uint8_t)b;
    return (uint8_t)c;
}

static bool png_unfilter(uint8_t* raw, uint32_t height, uint32_t stride, uint32_t filter_bpp) {
    for (uint32_t y = 0; y < height; y++) {
        uint8_t* row = raw + y * (stride + 1);
        uint8_t ftype = *row;
        uint8_t* curr = row + 1;
        const uint8_t* prev = (y > 0) ? (raw + (y - 1) * (stride + 1) + 1) : NULL;

        switch (ftype) {
            case 0:
                break;
            case 1:
                for (uint32_t i = filter_bpp; i < stride; i++) {
                    curr[i] = (uint8_t)(curr[i] + curr[i - filter_bpp]);
                }
                break;
            case 2:
                if (prev) {
                    for (uint32_t i = 0; i < stride; i++) {
                        curr[i] = (uint8_t)(curr[i] + prev[i]);
                    }
                }
                break;
            case 3:
                for (uint32_t i = 0; i < stride; i++) {
                    uint32_t a = (i >= filter_bpp) ? curr[i - filter_bpp] : 0;
                    uint32_t b = prev ? prev[i] : 0;
                    curr[i] = (uint8_t)(curr[i] + ((a + b) >> 1));
                }
                break;
            case 4:
                for (uint32_t i = 0; i < stride; i++) {
                    int32_t a = (i >= filter_bpp) ? (int32_t)curr[i - filter_bpp] : 0;
                    int32_t b = prev ? (int32_t)prev[i] : 0;
                    int32_t c = (prev && i >= filter_bpp) ? (int32_t)prev[i - filter_bpp] : 0;
                    curr[i] = (uint8_t)(curr[i] + paeth_predictor(a, b, c));
                }
                break;
            default:
                return false;
        }
    }
    return true;
}

libimg_image_t* img_decode_png(const uint8_t* data, uint32_t size, const libimg_allocator_t* allocator) {
    if (!data || size < 33 || !allocator || !allocator->alloc || !allocator->free) return NULL;

    static const uint8_t png_sig[] = { 0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A };
    for (uint32_t i = 0; i < 8; i++) {
        if (data[i] != png_sig[i]) return NULL;
    }

    uint32_t width = 0, height = 0;
    uint8_t bit_depth = 0, color_type = 0, compression = 0, filter_method = 0, interlace = 0;
    bool has_ihdr = false;

    uint8_t palette[256 * 3];
    uint32_t palette_entries = 0;
    uint8_t trns_alpha[128 + 128];
    png_memset(trns_alpha, 0xFF, sizeof(trns_alpha));
    bool has_trns_key = false;
    uint16_t trns_r = 0, trns_g = 0, trns_b = 0;

    uint32_t total_idat_size = 0;
    uint32_t pos = 8;

    while (pos + 12 <= size) {
        uint32_t chunk_len  = read_be32(data + pos);
        uint32_t chunk_type = read_be32(data + pos + 4);
        if (pos + 12 + chunk_len > size) return NULL;

        const uint8_t* chunk_data = data + pos + 8;

        if (chunk_type == 0x49484452) {
            if (chunk_len < 13 || has_ihdr) return NULL;
            width         = read_be32(chunk_data);
            height        = read_be32(chunk_data + 4);
            bit_depth     = *(chunk_data + 8);
            color_type    = *(chunk_data + 9);
            compression   = *(chunk_data + 10);
            filter_method = *(chunk_data + 11);
            interlace     = *(chunk_data + 12);
            has_ihdr      = true;
        } else if (chunk_type == 0x504C5445) {
            if (chunk_len % 3 != 0 || chunk_len > 256 * 3) return NULL;
            palette_entries = chunk_len / 3;
            png_memcpy(palette, chunk_data, chunk_len);
        } else if (chunk_type == 0x74524E53) {
            if (color_type == 3 && chunk_len <= 256) {
                png_memcpy(trns_alpha, chunk_data, chunk_len);
            } else if (color_type == 0 && chunk_len >= 2) {
                has_trns_key = true;
                trns_r = ((uint16_t)(*chunk_data) << 8) | *(chunk_data + 1);
            } else if (color_type == 2 && chunk_len >= 6) {
                has_trns_key = true;
                trns_r = ((uint16_t)(*chunk_data) << 8) | *(chunk_data + 1);
                trns_g = ((uint16_t)(*(chunk_data + 2)) << 8) | *(chunk_data + 3);
                trns_b = ((uint16_t)(*(chunk_data + 4)) << 8) | *(chunk_data + 5);
            }
        } else if (chunk_type == 0x49444154) {
            total_idat_size += chunk_len;
        } else if (chunk_type == 0x49454E44) {
            break;
        }

        pos += 12 + chunk_len;
    }

    if (!has_ihdr || width == 0 || height == 0 || total_idat_size == 0) return NULL;
    if (compression != 0 || filter_method != 0 || interlace != 0) return NULL;
    uint32_t channels = 0;
    switch (color_type) {
        case 0:
            if (bit_depth != 1 && bit_depth != 2 && bit_depth != 4 && bit_depth != 8 && bit_depth != 16) return NULL;
            channels = 1;
        break;
        case 2:
            if (bit_depth != 8 && bit_depth != 16) return NULL;
            channels = 3;
        break;
        case 3:
            if (bit_depth != 1 && bit_depth != 2 && bit_depth != 4 && bit_depth != 8) return NULL;
            if (palette_entries == 0) return NULL;
            channels = 1;
        break;
        case 4:
            if (bit_depth != 8 && bit_depth != 16) return NULL;
            channels = 2;
        break;
        case 6:
            if (bit_depth != 8 && bit_depth != 16) return NULL;
            channels = 4;
        break;
        default:
            return NULL;
    }

    uint32_t bits_per_pixel = channels * bit_depth;
    uint32_t filter_bpp     = (bits_per_pixel + 7) / 8;
    uint32_t stride         = (width * bits_per_pixel + 7) / 8;
    uint32_t raw_size       = height * (stride + 1);

    uint8_t* idat_buf = (uint8_t*)allocator->alloc(total_idat_size);
    uint8_t* raw_buf  = (uint8_t*)allocator->alloc(raw_size);
    if (!idat_buf || !raw_buf) {
        if (raw_buf)  allocator->free(raw_buf);
        if (idat_buf) allocator->free(idat_buf);
        return NULL;
    }

    uint32_t idat_offset = 0;
    pos = 8;
    while (pos + 12 <= size) {
        uint32_t chunk_len  = read_be32(data + pos);
        uint32_t chunk_type = read_be32(data + pos + 4);
        if (chunk_type == 0x49444154) {
            png_memcpy(idat_buf + idat_offset, data + pos + 8, chunk_len);
            idat_offset += chunk_len;
        } else if (chunk_type == 0x49454E44) {
            break;
        }
        pos += 12 + chunk_len;
    }

    uint32_t decompressed_bytes = 0;
    bool ok = zlib_decompress(idat_buf, total_idat_size, raw_buf, raw_size, &decompressed_bytes);
    allocator->free(idat_buf);

    if (!ok || decompressed_bytes != raw_size) {
        allocator->free(raw_buf);
        return NULL;
    }

    if (!png_unfilter(raw_buf, height, stride, filter_bpp)) {
        allocator->free(raw_buf);
        return NULL;
    }

    libimg_image_t* out_img = (libimg_image_t*)allocator->alloc(sizeof(libimg_image_t));
    uint32_t* pixels = (uint32_t*)allocator->alloc(width * height * sizeof(uint32_t));
    if (!out_img || !pixels) {
        if (pixels)  allocator->free(pixels);
        if (out_img) allocator->free(out_img);
        allocator->free(raw_buf);
        return NULL;
    }

    for (uint32_t y = 0; y < height; y++) {
        const uint8_t* row = raw_buf + y * (stride + 1) + 1;

        for (uint32_t x = 0; x < width; x++) {
            uint8_t r = 0, g = 0, b = 0, a = 0xFF;

            if (color_type == 6) {
                if (bit_depth == 8) {
                    r = row[x * 4 + 0];
                    g = row[x * 4 + 1];
                    b = row[x * 4 + 2];
                    a = row[x * 4 + 3];
                } else {
                    r = row[x * 8 + 0];
                    g = row[x * 8 + 2];
                    b = row[x * 8 + 4];
                    a = row[x * 8 + 6];
                }
            } else if (color_type == 2) {
                if (bit_depth == 8) {
                    r = row[x * 3 + 0];
                    g = row[x * 3 + 1];
                    b = row[x * 3 + 2];
                    if (has_trns_key && r == (uint8_t)trns_r && g == (uint8_t)trns_g && b == (uint8_t)trns_b) a = 0;
                } else {
                    uint16_t r16 = ((uint16_t)row[x * 6 + 0] << 8) | row[x * 6 + 1];
                    uint16_t g16 = ((uint16_t)row[x * 6 + 2] << 8) | row[x * 6 + 3];
                    uint16_t b16 = ((uint16_t)row[x * 6 + 4] << 8) | row[x * 6 + 5];
                    r = (uint8_t)(r16 >> 8);
                    g = (uint8_t)(g16 >> 8);
                    b = (uint8_t)(b16 >> 8);
                    if (has_trns_key && r16 == trns_r && g16 == trns_g && b16 == trns_b) a = 0;
                }
            } else if (color_type == 4) {
                if (bit_depth == 8) {
                    r = g = b = row[x * 2 + 0];
                    a = row[x * 2 + 1];
                } else {
                    r = g = b = row[x * 4 + 0];
                    a = row[x * 4 + 2];
                }
            } else if (color_type == 0) {
                if (bit_depth == 16) {
                    uint16_t g16 = ((uint16_t)row[x * 2] << 8) | row[x * 2 + 1];
                    r = g = b = (uint8_t)(g16 >> 8);
                    if (has_trns_key && g16 == trns_r) a = 0;
                } else if (bit_depth == 8) {
                    r = g = b = row[x];
                    if (has_trns_key && r == (uint8_t)trns_r) a = 0;
                } else {
                    uint32_t ppb = 8 / bit_depth;
                    uint8_t mask = (uint8_t)((1U << bit_depth) - 1U);
                    uint32_t shift = (ppb - 1 - (x % ppb)) * bit_depth;
                    uint8_t sample = (row[x / ppb] >> shift) & mask;
                    if (has_trns_key && sample == (uint8_t)trns_r) a = 0;
                    uint8_t scaled = (uint8_t)((sample * 255U) / mask);
                    r = g = b = scaled;
                }
            } else if (color_type == 3) {
                uint8_t idx_val = 0;
                if (bit_depth == 8) {
                    idx_val = row[x];
                } else {
                    uint32_t ppb = 8 / bit_depth;
                    uint8_t mask = (uint8_t)((1U << bit_depth) - 1U);
                    uint32_t shift = (ppb - 1 - (x % ppb)) * bit_depth;
                    idx_val = (row[x / ppb] >> shift) & mask;
                }
                if (idx_val >= palette_entries) idx_val = 0;
                r = palette[idx_val * 3 + 0];
                g = palette[idx_val * 3 + 1];
                b = palette[idx_val * 3 + 2];
                a = trns_alpha[idx_val];
            }

            pixels[y * width + x] = ((uint32_t)a << 24) |
            ((uint32_t)r << 16) |
            ((uint32_t)g << 8)  |
            (uint32_t)b;
        }
    }

    allocator->free(raw_buf);

    out_img->format = LIBIMG_FMT_PNG;
    out_img->width  = width;
    out_img->height = height;
    out_img->pixels = pixels;
    return out_img;
}


