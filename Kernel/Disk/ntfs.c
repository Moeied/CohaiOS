/* =======================================================================
 * COHAI-OS NTFS FILESYSTEM DRIVER (DEL 1/3)
 * Fil: Kernel/Disk/ntfs.c
 * DESCRIPTION: Leser NTFS-partisjoner (BPB, $MFT med USA-fixup,
 *              resident/non-resident $DATA og katalogindekser) og
 *              registrerer seg i disk_manager sitt VFS-grensesnitt.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "disk_internal.h"
#include "memory_manager.h"

#define NTFS_MFT_ROOT_DIR      5U
#define NTFS_ATTR_FILE_NAME    0x30U
#define NTFS_ATTR_DATA         0x80U
#define NTFS_ATTR_INDEX_ROOT   0x90U
#define NTFS_ATTR_INDEX_ALLOC  0xA0U
#define NTFS_ATTR_END          0xFFFFFFFFU

#define NTFS_FILE_FLAG_IN_USE  0x0001U
#define NTFS_FILE_FLAG_DIR     0x0002U

typedef struct {
    uint8_t  jump[3];
    char     oem_id[8];            /* "NTFS    " */
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t  zero1[3];
    uint16_t unused1;
    uint8_t  media_descriptor;
    uint16_t zero2;
    uint16_t sectors_per_track;
    uint16_t number_of_heads;
    uint32_t hidden_sectors;
    uint32_t unused2;
    uint32_t unused3;
    uint64_t total_sectors;
    uint64_t mft_cluster;
    uint64_t mft_mirr_cluster;
    int8_t   clusters_per_mft_record;
    uint8_t  reserved1[3];
    int8_t   clusters_per_index_block;
    uint8_t  reserved2[3];
    uint64_t volume_serial;
    uint32_t checksum;
} __attribute__((packed)) ntfs_bpb_t;

typedef struct {
    char     magic[4];             /* "FILE" */
    uint16_t usa_offset;
    uint16_t usa_count;
    uint64_t lsn;
    uint16_t sequence_number;
    uint16_t hard_link_count;
    uint16_t first_attr_offset;
    uint16_t flags;
    uint32_t used_size;
    uint32_t allocated_size;
    uint64_t base_mft_record;
    uint16_t next_attr_id;
} __attribute__((packed)) ntfs_mft_header_t;

typedef struct {
    uint32_t type;
    uint32_t length;
    uint8_t  non_resident;
    uint8_t  name_length;
    uint16_t name_offset;
    uint16_t flags;
    uint16_t attribute_id;
    union {
        struct {
            uint32_t value_length;
            uint16_t value_offset;
            uint8_t  indexed_flag;
            uint8_t  padding;
        } __attribute__((packed)) resident;
        struct {
            uint64_t lowest_vcn;
            uint64_t highest_vcn;
            uint16_t datarun_offset;
            uint16_t compression_unit;
            uint32_t padding;
            uint64_t allocated_size;
            uint64_t data_size;
            uint64_t initialized_size;
        } __attribute__((packed)) non_resident;
    } data;
} __attribute__((packed)) ntfs_attr_header_t;

typedef struct {
    bool     mounted;
    uint8_t  drive_id;
    uint32_t part_lba;
    uint32_t bytes_per_sector;
    uint32_t sectors_per_cluster;
    uint32_t bytes_per_cluster;
    uint32_t mft_start_lba;
    uint32_t mft_record_size;
} ntfs_fs_state_t;

static ntfs_fs_state_t g_ntfs = {0};

extern uint32_t vmm_alloker_sammenhengende_sider(uint32_t antall_sider);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);

static bool ntfs_vfs_probe(uint8_t drive_id, uint32_t part_lba) {
    uint8_t sec[16 * 32];
    if (disk_read_block(drive_id, part_lba, sec) != 0) return false;
    if (*(sec + 510) != 0x55 || *(sec + 511) != 0xAA) return false;

    return (*(sec + 3) == 'N' && *(sec + 4) == 'T' &&
    *(sec + 5) == 'F' && *(sec + 6) == 'S' &&
    *(sec + 7) == ' ' && *(sec + 8) == ' ');
}

static bool ntfs_vfs_mount(uint8_t drive_id, uint32_t part_lba) {
    uint8_t sec[16 * 32];
    if (disk_read_block(drive_id, part_lba, sec) != 0) return false;

    ntfs_bpb_t *bpb = (ntfs_bpb_t *)sec;
    if (bpb->bytes_per_sector == 0 || bpb->sectors_per_cluster == 0) return false;

    g_ntfs.mounted             = true;
    g_ntfs.drive_id            = drive_id;
    g_ntfs.part_lba            = part_lba;
    g_ntfs.bytes_per_sector    = bpb->bytes_per_sector;
    g_ntfs.sectors_per_cluster = bpb->sectors_per_cluster;
    g_ntfs.bytes_per_cluster   = g_ntfs.bytes_per_sector * g_ntfs.sectors_per_cluster;
    g_ntfs.mft_start_lba       = part_lba + ((uint32_t)bpb->mft_cluster * g_ntfs.sectors_per_cluster);

    if (bpb->clusters_per_mft_record < 0) {
        g_ntfs.mft_record_size = 1U << (uint32_t)(-bpb->clusters_per_mft_record);
    } else {
        g_ntfs.mft_record_size = (uint32_t)bpb->clusters_per_mft_record * g_ntfs.bytes_per_cluster;
    }

    return (g_ntfs.mft_record_size >= 512U && g_ntfs.mft_record_size <= 4096U);
}

/* Leser en MFT-post og kjører NTFS Update Sequence Array (USA) fixup */
static bool ntfs_read_mft_record(uint32_t record_index, uint8_t *out_rec) {
    if (!g_ntfs.mounted || !out_rec) return false;

    uint32_t sectors_per_rec = g_ntfs.mft_record_size / 512U;
    uint32_t start_lba       = g_ntfs.mft_start_lba + (record_index * sectors_per_rec);

    for (uint32_t s = 0; s < sectors_per_rec; s++) {
        if (disk_read_block(g_ntfs.drive_id, start_lba + s, out_rec + (s * 512U)) != 0) {
            return false;
        }
    }

    ntfs_mft_header_t *hdr = (ntfs_mft_header_t *)out_rec;
    if (*(hdr->magic + 0) != 'F' || *(hdr->magic + 1) != 'I' ||
        *(hdr->magic + 2) != 'L' || *(hdr->magic + 3) != 'E') {
        return false;
        }

        /* USA-fixup: gjenopprett de siste 2 bytene i hver 512-bytes sektor */
        if (hdr->usa_offset > 0 && hdr->usa_count > 1 &&
            (uint32_t)hdr->usa_offset + ((uint32_t)hdr->usa_count * 2U) <= g_ntfs.mft_record_size) {
            uint16_t *usa = (uint16_t *)(out_rec + hdr->usa_offset);
        uint16_t usn  = *(usa + 0);

    for (uint16_t i = 1; i < hdr->usa_count; i++) {
        uint32_t sec_end_off = ((uint32_t)i * 512U) - 2U;
        if (sec_end_off + 2U <= g_ntfs.mft_record_size) {
            uint16_t *sector_tail = (uint16_t *)(out_rec + sec_end_off);
            if (*sector_tail == usn) {
                *sector_tail = *(usa + i);
            }
        }
    }
            }

            return true;
}

/* =======================================================================
 * COHAI-OS NTFS FILESYSTEM DRIVER (DEL 2/3)
 * Fil: Kernel/Disk/ntfs.c
 * DESCRIPTION: Dekoding av NTFS Data Runs og lesing av $DATA-attributter.
 * ======================================================================= */

static bool ntfs_read_cluster(uint32_t cluster_num, uint8_t *dst) {
    if (!g_ntfs.mounted || !dst) return false;
    uint32_t lba = g_ntfs.part_lba + (cluster_num * g_ntfs.sectors_per_cluster);
    for (uint32_t s = 0; s < g_ntfs.sectors_per_cluster; s++) {
        if (disk_read_block(g_ntfs.drive_id, lba + s, dst + (s * 512U)) != 0) {
            return false;
        }
    }
    return true;
}

/* Leser et non-resident data-attributt via komprimerte NTFS Data Runs */
static bool ntfs_read_data_runs(const uint8_t *run_ptr,
                                const uint8_t *run_end,
                                uint8_t *out_buf,
                                uint32_t max_bytes) {
    if (!run_ptr || !run_end || !out_buf) return false;

    uint8_t *cluster_tmp = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ntfs.bytes_per_cluster);
    if (!cluster_tmp) return false;

    int32_t  current_lcn   = 0;
    uint32_t bytes_written = 0;

    while (run_ptr < run_end && *run_ptr != 0x00 && bytes_written < max_bytes) {
        uint8_t header     = *run_ptr++;
        uint8_t len_bytes  = header & 0x0FU;
        uint8_t off_bytes  = (header >> 4) & 0x0FU;

        if (len_bytes == 0 || (run_ptr + len_bytes + off_bytes) > run_end) break;

        uint32_t run_length = 0;
        for (uint8_t i = 0; i < len_bytes; i++) {
            run_length |= ((uint32_t)(*run_ptr++)) << (i * 8U);
        }

        int32_t lcn_delta = 0;
        for (uint8_t i = 0; i < off_bytes; i++) {
            lcn_delta |= ((int32_t)(*run_ptr++)) << (i * 8U);
        }
        /* Fortegnsutvidelse (sign-extend) for negativ relativ klynge-offset */
        if (off_bytes > 0 && off_bytes < 4 && (lcn_delta & (1 << ((off_bytes * 8U) - 1U)))) {
            lcn_delta |= (int32_t)(0xFFFFFFFFU << (off_bytes * 8U));
        }

        current_lcn += lcn_delta;

        for (uint32_t c = 0; c < run_length && bytes_written < max_bytes; c++) {
            uint32_t rem  = max_bytes - bytes_written;
            uint32_t copy = (rem < g_ntfs.bytes_per_cluster) ? rem : g_ntfs.bytes_per_cluster;

            if (off_bytes == 0) {
                /* Sparse run (null-klynge) */
                for (uint32_t k = 0; k < copy; k++) *(out_buf + bytes_written + k) = 0;
            } else {
                if (!ntfs_read_cluster((uint32_t)current_lcn + c, cluster_tmp)) {
                    memory_manager_free(cluster_tmp);
                    return false;
                }
                for (uint32_t k = 0; k < copy; k++) {
                    *(out_buf + bytes_written + k) = *(cluster_tmp + k);
                }
            }
            bytes_written += copy;
        }
    }

    memory_manager_free(cluster_tmp);
    return (bytes_written > 0 || max_bytes == 0);
}

/* Finner et spesifikt attributt (f.eks. NTFS_ATTR_DATA) i en MFT-post */
static const ntfs_attr_header_t* ntfs_find_attr(const uint8_t *mft_rec, uint32_t target_type) {
    if (!mft_rec) return NULL;
    const ntfs_mft_header_t *hdr = (const ntfs_mft_header_t *)mft_rec;
    uint32_t offset = hdr->first_attr_offset;

    while (offset + 16U <= g_ntfs.mft_record_size) {
        const ntfs_attr_header_t *attr = (const ntfs_attr_header_t *)(mft_rec + offset);
        if (attr->type == NTFS_ATTR_END || attr->length == 0) break;

        /* Velg kun navnløse hovedattributter (name_length == 0) */
        if (attr->type == target_type && attr->name_length == 0) {
            return attr;
        }
        offset += attr->length;
    }
    return NULL;
}

static uint32_t ntfs_get_data_size(const uint8_t *mft_rec) {
    const ntfs_attr_header_t *data_attr = ntfs_find_attr(mft_rec, NTFS_ATTR_DATA);
    if (!data_attr) return 0;

    if (data_attr->non_resident == 0) {
        return data_attr->data.resident.value_length;
    }
    return (uint32_t)data_attr->data.non_resident.data_size;
}

static bool ntfs_extract_data(const uint8_t *mft_rec, uint8_t *out_buf, uint32_t max_bytes) {
    const ntfs_attr_header_t *data_attr = ntfs_find_attr(mft_rec, NTFS_ATTR_DATA);
    if (!data_attr || !out_buf) return false;

    if (data_attr->non_resident == 0) {
        uint32_t vlen = data_attr->data.resident.value_length;
        uint32_t copy = (vlen < max_bytes) ? vlen : max_bytes;
        const uint8_t *src = ((const uint8_t *)data_attr) + data_attr->data.resident.value_offset;
        for (uint32_t i = 0; i < copy; i++) *(out_buf + i) = *(src + i);
        return true;
    }

    const uint8_t *run_start = ((const uint8_t *)data_attr) + data_attr->data.non_resident.datarun_offset;
    const uint8_t *run_end   = ((const uint8_t *)data_attr) + data_attr->length;
    return ntfs_read_data_runs(run_start, run_end, out_buf, max_bytes);
}

/* =======================================================================
 * COHAI-OS NTFS FILESYSTEM DRIVER (DEL 3/3)
 * Fil: Kernel/Disk/ntfs.c
 * DESCRIPTION: Katalogindeks ($INDEX_ROOT / $INDEX_ALLOCATION) og VFS-API.
 * ======================================================================= */

static void ntfs_utf16_to_ascii(const uint16_t *u16, uint8_t u16_len, char *out, uint32_t max_len) {
    uint32_t pos = 0;
    for (uint8_t i = 0; i < u16_len && pos < (max_len - 1U); i++) {
        uint16_t ch = *(u16 + i);
        *(out + pos++) = (ch < 128U) ? (char)ch : '?';
    }
    *(out + pos) = '\0';
}

static bool ntfs_name_match_ci(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = (*a >= 'a' && *a <= 'z') ? (char)(*a - 32) : *a;
        char cb = (*b >= 'a' && *b <= 'z') ? (char)(*b - 32) : *b;
        if (ca != cb) return false;
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

/* Skanner en sekvens av NTFS Index Entries i en indeksbuffer */
static int ntfs_scan_index_entries(const uint8_t *entries_start,
                                   const uint8_t *entries_end,
                                   const char *target_name,
                                   uint32_t *out_found_mft,
                                   fs_dir_callback_t cb,
                                   void *ctx) {
    int count = 0;
    const uint8_t *p = entries_start;
    char name_buf[8 * 16];

    while (p + 16U <= entries_end) {
        uint32_t mft_ref   = *(const uint32_t *)(p + 0); /* Nedre 32 bits av 48-bit MFT-ref */
        uint16_t entry_len = *(const uint16_t *)(p + 8);
        uint16_t key_len   = *(const uint16_t *)(p + 10);
        uint16_t idx_flags = *(const uint16_t *)(p + 12);

        if (entry_len < 16U || (p + entry_len) > entries_end) break;

        /* Bit 1 (0x02) = Siste (tomme) indeksoppføring i noden */
        if ((idx_flags & 0x02U) != 0) break;

        if (key_len >= 66U && mft_ref >= 16U) {
            const uint8_t  *fn_attr  = p + 16U;
            uint32_t        file_flags = *(const uint32_t *)(fn_attr + 56);
            uint8_t         name_len   = *(fn_attr + 64);
            uint8_t         name_ns    = *(fn_attr + 65);
            const uint16_t *u16_name   = (const uint16_t *)(fn_attr + 66);

            /* Hopp over rene DOS 8.3-aliaser (namespace 2) hvis Win32-navn finnes */
            if (name_ns != 2U && name_len > 0) {
                ntfs_utf16_to_ascii(u16_name, name_len, name_buf, sizeof(name_buf));

                if (*(name_buf + 0) != '$' &&
                    !(name_len == 1 && *(name_buf + 0) == '.') &&
                    !(name_len == 2 && *(name_buf + 0) == '.' && *(name_buf + 1) == '.')) {

                    if (target_name != NULL && out_found_mft != NULL) {
                        if (ntfs_name_match_ci(name_buf, target_name)) {
                            *out_found_mft = mft_ref;
                            return 1;
                        }
                    } else if (cb != NULL) {
                        uint8_t attr = ((file_flags & 0x10000000U) != 0) ? 0x10U : 0x00U;
                        uint32_t fsize = 0;

                        if (attr == 0) {
                            uint8_t *child_rec = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ntfs.mft_record_size);
                            if (child_rec != NULL) {
                                if (ntfs_read_mft_record(mft_ref, child_rec)) {
                                    fsize = ntfs_get_data_size(child_rec);
                                }
                                memory_manager_free(child_rec);
                            }
                        }

                        cb(name_buf, attr, fsize, ctx);
                        count++;
                    }
                }
            }
        }

        p += entry_len;
    }

    return count;
}

/* Skanner både $INDEX_ROOT og eventuell $INDEX_ALLOCATION for en mappe-MFT */
static int ntfs_traverse_directory(const uint8_t *dir_mft_rec,
                                   const char *target_name,
                                   uint32_t *out_found_mft,
                                   fs_dir_callback_t cb,
                                   void *ctx) {
    int total_count = 0;
    const ntfs_mft_header_t *hdr = (const ntfs_mft_header_t *)dir_mft_rec;
    uint32_t offset = hdr->first_attr_offset;

    while (offset + 16U <= g_ntfs.mft_record_size) {
        const ntfs_attr_header_t *attr = (const ntfs_attr_header_t *)(dir_mft_rec + offset);
        if (attr->type == NTFS_ATTR_END || attr->length == 0) break;

        if (attr->type == NTFS_ATTR_INDEX_ROOT && attr->non_resident == 0) {
            const uint8_t *val = ((const uint8_t *)attr) + attr->data.resident.value_offset;
            uint32_t val_len   = attr->data.resident.value_length;
            if (val_len >= 32U) {
                /* Index Root Header (16 bytes) + Index Node Header (16 bytes) */
                uint32_t first_entry_off = *(const uint32_t *)(val + 16U);
                uint32_t total_node_size = *(const uint32_t *)(val + 20U);
                const uint8_t *start = val + 16U + first_entry_off;
                const uint8_t *end   = val + 16U + total_node_size;
                if (end <= val + val_len && start < end) {
                    int res = ntfs_scan_index_entries(start, end, target_name, out_found_mft, cb, ctx);
                    if (target_name != NULL && res > 0) return 1;
                    total_count += res;
                }
            }
        } else if (attr->type == NTFS_ATTR_INDEX_ALLOC && attr->non_resident != 0) {
            uint32_t alloc_bytes = (uint32_t)attr->data.non_resident.data_size;
            if (alloc_bytes >= 4096U && alloc_bytes <= (256U * 1024U)) {
                uint8_t *indx_buf = (uint8_t *)(uintptr_t)memory_manager_allocate(alloc_bytes);
                if (indx_buf != NULL) {
                    const uint8_t *r_start = ((const uint8_t *)attr) + attr->data.non_resident.datarun_offset;
                    const uint8_t *r_end   = ((const uint8_t *)attr) + attr->length;
                    if (ntfs_read_data_runs(r_start, r_end, indx_buf, alloc_bytes)) {
                        for (uint32_t blk = 0; blk + 4096U <= alloc_bytes; blk += 4096U) {
                            uint8_t *ib = indx_buf + blk;
                            if (*(ib + 0) == 'I' && *(ib + 1) == 'N' && *(ib + 2) == 'D' && *(ib + 3) == 'X') {
                                /* USA-fixup på INDX-blokk */
                                uint16_t u_off = *(uint16_t *)(ib + 4);
                                uint16_t u_cnt = *(uint16_t *)(ib + 6);
                                if (u_off > 0 && u_cnt > 1 && (u_off + u_cnt * 2U) <= 4096U) {
                                    uint16_t *usa = (uint16_t *)(ib + u_off);
                                    uint16_t usn  = *(usa + 0);
                                    for (uint16_t u = 1; u < u_cnt; u++) {
                                        uint16_t *tail = (uint16_t *)(ib + (u * 512U) - 2U);
                                        if (*tail == usn) *tail = *(usa + u);
                                    }
                                }

                                uint32_t first_off = *(uint32_t *)(ib + 24U);
                                uint32_t node_size = *(uint32_t *)(ib + 28U);
                                const uint8_t *start = ib + 24U + first_off;
                                const uint8_t *end   = ib + 24U + node_size;
                                if (end <= ib + 4096U && start < end) {
                                    int res = ntfs_scan_index_entries(start, end, target_name, out_found_mft, cb, ctx);
                                    if (target_name != NULL && res > 0) {
                                        memory_manager_free(indx_buf);
                                        return 1;
                                    }
                                    total_count += res;
                                }
                            }
                        }
                    }
                    memory_manager_free(indx_buf);
                }
            }
        }

        offset += attr->length;
    }

    return (target_name != NULL) ? 0 : total_count;
}

static uint32_t ntfs_resolve_path(const char *rel_path, uint8_t *out_mft_rec) {
    if (!g_ntfs.mounted || !rel_path || !out_mft_rec) return 0;

    uint32_t curr_mft = NTFS_MFT_ROOT_DIR;
    if (!ntfs_read_mft_record(curr_mft, out_mft_rec)) return 0;

    const char *p = rel_path;
    while (*p == '/') p++;
    if (*p == '\0') return curr_mft;

    char segment[8 * 16];
    while (*p != '\0') {
        int s = 0;
        while (*p != '\0' && *p != '/' && s < 127) {
            *(segment + s++) = *p++;
        }
        *(segment + s) = '\0';
        while (*p == '/') p++;

        uint32_t next_mft = 0;
        if (ntfs_traverse_directory(out_mft_rec, segment, &next_mft, NULL, NULL) <= 0 || next_mft == 0) {
            return 0;
        }
        curr_mft = next_mft;
        if (!ntfs_read_mft_record(curr_mft, out_mft_rec)) return 0;
    }

    return curr_mft;
}

/* -----------------------------------------------------------------------
 * VFS-grensesnitt for NTFS
 * ----------------------------------------------------------------------- */
static uint8_t* ntfs_vfs_read_file(void *fs_ctx, const char *rel_path) {
    (void)fs_ctx;
    uint8_t *mft_rec = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ntfs.mft_record_size);
    if (!mft_rec) return NULL;

    if (ntfs_resolve_path(rel_path, mft_rec) == 0) {
        memory_manager_free(mft_rec);
        return NULL;
    }

    uint32_t fsize = ntfs_get_data_size(mft_rec);
    if (fsize == 0) {
        memory_manager_free(mft_rec);
        return NULL;
    }

    uint32_t pages = (fsize + 4095U) / 4096U;
    uint8_t *buf = (uint8_t *)(uintptr_t)memory_manager_allocate(pages * 4096U);
if (!buf) {
memory_manager_free(mft_rec);
return NULL;
}
for (uint32_t i = 0; i < pages * 4096U; i++) *(buf + i) = 0;
bool ok = ntfs_extract_data(mft_rec, buf, fsize);
memory_manager_free(mft_rec);
if (!ok) {
memory_manager_free(buf);
return NULL;
}
return buf;
}
static uint8_t* ntfs_vfs_read_file_pages(void *fs_ctx, const char *rel_path, uint32_t *out_pages) {
(void)fs_ctx;
if (out_pages) *out_pages = 0;
uint8_t *mft_rec = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ntfs.mft_record_size);
if (!mft_rec) return NULL;
if (ntfs_resolve_path(rel_path, mft_rec) == 0) {
memory_manager_free(mft_rec);
return NULL;
}
uint32_t fsize = ntfs_get_data_size(mft_rec);
if (fsize == 0) {
memory_manager_free(mft_rec);
return NULL;
}
uint32_t pages = (fsize + 4095U) / 4096U;
uint8_t *buf = (uint8_t *)(uintptr_t)vmm_alloker_sammenhengende_sider(pages);
if (!buf) {
memory_manager_free(mft_rec);
return NULL;
}
for (uint32_t i = 0; i < pages * 4096U; i++) *(buf + i) = 0;
bool ok = ntfs_extract_data(mft_rec, buf, fsize);
memory_manager_free(mft_rec);
if (!ok) {
vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)buf, (uint64_t)pages);
return NULL;
}
if (out_pages) *out_pages = pages;
return buf;
}
static int ntfs_vfs_list_dir(void *fs_ctx, const char *rel_path, fs_dir_callback_t cb, void *ctx) {
(void)fs_ctx;
if (!cb) return -1;
uint8_t *mft_rec = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ntfs.mft_record_size);
if (!mft_rec) return -2;
if (ntfs_resolve_path(rel_path, mft_rec) == 0) {
memory_manager_free(mft_rec);
return -3;
}
int count = ntfs_traverse_directory(mft_rec, NULL, NULL, cb, ctx);
memory_manager_free(mft_rec);
return count;
}
static int ntfs_vfs_file_size(void *fs_ctx, const char *rel_path) {
(void)fs_ctx;
uint8_t *mft_rec = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ntfs.mft_record_size);
if (!mft_rec) return -1;
if (ntfs_resolve_path(rel_path, mft_rec) == 0) {
memory_manager_free(mft_rec);
return -1;
}
int sz = (int)ntfs_get_data_size(mft_rec);
memory_manager_free(mft_rec);
return sz;
}
static const fs_driver_t ntfs_vfs_driver = {
.name            = "NTFS",
.probe           = ntfs_vfs_probe,
.mount           = ntfs_vfs_mount,
.read_file       = ntfs_vfs_read_file,
.read_file_pages = ntfs_vfs_read_file_pages,
.write_file      = NULL,
.list_dir        = ntfs_vfs_list_dir,
.make_dir        = NULL,
.delete_file     = NULL,
.delete_dir      = NULL,
.file_size       = ntfs_vfs_file_size,
.format          = NULL
};
const fs_driver_t* ntfs_get_vfs_driver(void) {
return &ntfs_vfs_driver;
}
