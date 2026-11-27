/* =======================================================================
 * COHAI-OS EXT2 / EXT3 / EXT4 FILESYSTEM DRIVER (DEL 1/3)
 * Fil: Kernel/Disk/ext2.c
 * DESCRIPTION: Leser ext2, ext3 og ext4 (extents + 64-bit BGDT) og
 *              registrerer seg i disk_manager sitt VFS-grensesnitt.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "disk_internal.h"
#include "memory_manager.h"

#define EXT2_SUPER_MAGIC      0xEF53U
#define EXT2_ROOT_INO         2U
#define EXT4_EXTENTS_FL       0x00080000U
#define EXT4_EXTENT_MAGIC     0xF30AU

#define EXT2_FT_DIR           2U

typedef struct {
    uint32_t s_inodes_count;
    uint32_t s_blocks_count;
    uint32_t s_r_blocks_count;
    uint32_t s_free_blocks_count;
    uint32_t s_free_inodes_count;
    uint32_t s_first_data_block;
    uint32_t s_log_block_size;
    uint32_t s_log_frag_size;
    uint32_t s_blocks_per_group;
    uint32_t s_frags_per_group;
    uint32_t s_inodes_per_group;
    uint32_t s_mtime;
    uint32_t s_wtime;
    uint16_t s_mnt_count;
    uint16_t s_max_mnt_count;
    uint16_t s_magic;
    uint16_t s_state;
    uint16_t s_errors;
    uint16_t s_minor_rev_level;
    uint32_t s_lastcheck;
    uint32_t s_checkinterval;
    uint32_t s_creator_os;
    uint32_t s_rev_level;
    uint16_t s_def_resuid;
    uint16_t s_def_resgid;
    /* EXT2_DYNAMIC_REV og ext4-felt */
    uint32_t s_first_ino;
    uint16_t s_inode_size;
    uint16_t s_block_group_nr;
    uint32_t s_feature_compat;
    uint32_t s_feature_incompat;
    uint32_t s_feature_ro_compat;
    uint8_t  s_uuid;
    char     s_volume_name;
    char     s_last_mounted;
    uint32_t s_algo_bitmap;
    uint8_t  s_prealloc_blocks;
    uint8_t  s_prealloc_dir_blocks;
    uint16_t s_reserved_gdt_blocks;
    uint8_t  s_journal_uuid;
    uint32_t s_journal_inum;
    uint32_t s_journal_dev;
    uint32_t s_last_orphan;
    uint32_t s_hash_seed;
    uint8_t  s_def_hash_version;
    uint8_t  s_jnl_backup_type;
    uint16_t s_desc_size;
} __attribute__((packed)) ext2_superblock_t;

typedef struct {
    uint32_t bg_block_bitmap;
    uint32_t bg_inode_bitmap;
    uint32_t bg_inode_table;
    uint16_t bg_free_blocks_count;
    uint16_t bg_free_inodes_count;
    uint16_t bg_used_dirs_count;
    uint16_t bg_flags;
    uint32_t bg_exclude_bitmap_lo;
    uint16_t bg_block_bitmap_csum_lo;
    uint16_t bg_inode_bitmap_csum_lo;
    uint16_t bg_itable_unused_lo;
    uint16_t bg_checksum;
} __attribute__((packed)) ext2_group_desc_t;

typedef struct {
    uint16_t i_mode;
    uint16_t i_uid;
    uint32_t i_size;
    uint32_t i_atime;
    uint32_t i_ctime;
    uint32_t i_mtime;
    uint32_t i_dtime;
    uint16_t i_gid;
    uint16_t i_links_count;
    uint32_t i_blocks;
    uint32_t i_flags;
    uint32_t i_osd1;
    uint32_t i_block[3 * 5]; /* 15 x 32-bit ord (60 bytes) */
    uint32_t i_generation;
    uint32_t i_file_acl;
    uint32_t i_size_high;
    uint32_t i_faddr;
    uint8_t  i_osd2[3 * 4];
} __attribute__((packed)) ext2_inode_t;

typedef struct {
    uint32_t inode;
    uint16_t rec_len;
    uint8_t  name_len;
    uint8_t  file_type;
    char     name[4 * 64];
} __attribute__((packed)) ext2_dir_entry_t;

/* ext4 extent-strukturer */
typedef struct {
    uint16_t eh_magic;
    uint16_t eh_entries;
    uint16_t eh_max;
    uint16_t eh_depth;
    uint32_t eh_generation;
} __attribute__((packed)) ext4_extent_header_t;

typedef struct {
    uint32_t ee_block;
    uint16_t ee_len;
    uint16_t ee_start_hi;
    uint32_t ee_start_lo;
} __attribute__((packed)) ext4_extent_t;

typedef struct {
    uint32_t ei_block;
    uint32_t ei_leaf_lo;
    uint16_t ei_leaf_hi;
    uint16_t ei_unused;
} __attribute__((packed)) ext4_extent_idx_t;

typedef struct {
    bool     mounted;
    uint8_t  drive_id;
    uint32_t part_lba;
    uint32_t block_size;
    uint32_t sectors_per_block;
    uint32_t inodes_per_group;
    uint32_t blocks_per_group;
    uint32_t first_data_block;
    uint32_t inode_size;
    uint32_t desc_size;
} ext2_fs_state_t;

static ext2_fs_state_t g_ext2 = {0};

extern uint32_t vmm_alloker_sammenhengende_sider(uint32_t antall_sider);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);

static bool ext2_read_block(uint32_t block_num, uint8_t *dst) {
    if (!g_ext2.mounted || !dst) return false;
    uint32_t start_lba = g_ext2.part_lba + (block_num * g_ext2.sectors_per_block);
    for (uint32_t s = 0; s < g_ext2.sectors_per_block; s++) {
        if (disk_read_block(g_ext2.drive_id, start_lba + s, dst + (s * 512U)) != 0) {
            return false;
        }
    }
    return true;
}

static bool ext2_vfs_probe(uint8_t drive_id, uint32_t part_lba) {
    uint8_t sec[16 * 32];
    /* Superblokk starter alltid på byte offset 1024 (sektor +2 fra partisjonsstart) */
    if (disk_read_block(drive_id, part_lba + 2U, sec) != 0) return false;
    uint16_t magic = (uint16_t)(*(sec + 56) | (*(sec + 57) << 8));
    return (magic == EXT2_SUPER_MAGIC);
}

static bool ext2_vfs_mount(uint8_t drive_id, uint32_t part_lba) {
    uint8_t sb_buf[32 * 32]; /* 1024 bytes superblokk */
    if (disk_read_block(drive_id, part_lba + 2U, sb_buf) != 0) return false;
    if (disk_read_block(drive_id, part_lba + 3U, sb_buf + 512) != 0) return false;

    ext2_superblock_t *sb = (ext2_superblock_t *)sb_buf;
    if (sb->s_magic != EXT2_SUPER_MAGIC) return false;

    g_ext2.mounted           = true;
    g_ext2.drive_id          = drive_id;
    g_ext2.part_lba          = part_lba;
    g_ext2.block_size        = 1024U << sb->s_log_block_size;
    g_ext2.sectors_per_block = g_ext2.block_size / 512U;
    g_ext2.inodes_per_group  = sb->s_inodes_per_group;
    g_ext2.blocks_per_group  = sb->s_blocks_per_group;
    g_ext2.first_data_block  = sb->s_first_data_block;
    g_ext2.inode_size        = (sb->s_rev_level >= 1 && sb->s_inode_size >= 128) ? sb->s_inode_size : 128U;
    g_ext2.desc_size         = (sb->s_desc_size >= 64) ? sb->s_desc_size : 32U;

    return (g_ext2.sectors_per_block > 0 && g_ext2.inodes_per_group > 0);
}

/* =======================================================================
 * COHAI-OS EXT2 / EXT3 / EXT4 FILESYSTEM DRIVER (DEL 2/3)
 * Fil: Kernel/Disk/ext2.c
 * DESCRIPTION: Inode-oppslag og blokk-/extent-lesing for ext2, ext3 og ext4.
 * ======================================================================= */

static bool ext2_read_inode(uint32_t inode_num, ext2_inode_t *out_inode) {
    if (!g_ext2.mounted || inode_num == 0 || !out_inode) return false;

    uint32_t group        = (inode_num - 1U) / g_ext2.inodes_per_group;
    uint32_t index        = (inode_num - 1U) % g_ext2.inodes_per_group;
    uint32_t bgdt_block   = g_ext2.first_data_block + 1U;
    uint32_t descs_per_blk = g_ext2.block_size / g_ext2.desc_size;
    uint32_t target_bg_blk = bgdt_block + (group / descs_per_blk);
    uint32_t bg_offset     = (group % descs_per_blk) * g_ext2.desc_size;

    uint8_t *blk_buf = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ext2.block_size);
    if (!blk_buf) return false;

    if (!ext2_read_block(target_bg_blk, blk_buf)) {
        memory_manager_free(blk_buf);
        return false;
    }

    ext2_group_desc_t *gd = (ext2_group_desc_t *)(blk_buf + bg_offset);
    uint32_t inode_table_blk = gd->bg_inode_table;
    memory_manager_free(blk_buf);

    uint32_t inodes_per_blk = g_ext2.block_size / g_ext2.inode_size;
    uint32_t inode_blk      = inode_table_blk + (index / inodes_per_blk);
    uint32_t inode_offset   = (index % inodes_per_blk) * g_ext2.inode_size;

    uint8_t *itable_buf = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ext2.block_size);
    if (!itable_buf) return false;

    if (!ext2_read_block(inode_blk, itable_buf)) {
        memory_manager_free(itable_buf);
        return false;
    }

    uint8_t *src = itable_buf + inode_offset;
    uint8_t *dst = (uint8_t *)(uintptr_t)out_inode;
    uint32_t copy_len = (sizeof(ext2_inode_t) < g_ext2.inode_size) ? sizeof(ext2_inode_t) : g_ext2.inode_size;
    for (uint32_t i = 0; i < copy_len; i++) {
        *(dst + i) = *(src + i);
    }

    memory_manager_free(itable_buf);
    return true;
}

/* Rekursiv lesing av ext4 extent-noder (støtter både blad-extents og indeksnoder) */
static bool ext4_read_extent_node(const ext4_extent_header_t *eh,
                                  uint8_t *out_buf,
                                  uint32_t file_size,
                                  uint8_t *temp_blk) {
    if (!eh || eh->eh_magic != EXT4_EXTENT_MAGIC) return false;

    if (eh->eh_depth == 0) {
        const ext4_extent_t *extents = (const ext4_extent_t *)((const uint8_t *)eh + sizeof(ext4_extent_header_t));
        for (uint16_t e = 0; e < eh->eh_entries; e++) {
            uint32_t logical_blk = extents[e].ee_block;
            uint32_t phys_blk    = extents[e].ee_start_lo;
            uint16_t len         = extents[e].ee_len & 0x7FFFU;

            for (uint16_t b = 0; b < len; b++) {
                uint32_t byte_off = (logical_blk + b) * g_ext2.block_size;
                if (byte_off >= file_size) break;

                if (!ext2_read_block(phys_blk + b, temp_blk)) return false;

                uint32_t rem  = file_size - byte_off;
                uint32_t copy = (rem < g_ext2.block_size) ? rem : g_ext2.block_size;
                for (uint32_t k = 0; k < copy; k++) {
                    *(out_buf + byte_off + k) = *(temp_blk + k);
                }
            }
        }
        return true;
    }

    /* Indeksnode (eh_depth > 0): følg pekere ned til bladnivå */
    const ext4_extent_idx_t *idxs = (const ext4_extent_idx_t *)((const uint8_t *)eh + sizeof(ext4_extent_header_t));
    uint8_t *node_blk = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ext2.block_size);
    if (!node_blk) return false;

    for (uint16_t i = 0; i < eh->eh_entries; i++) {
        if (!ext2_read_block(idxs[i].ei_leaf_lo, node_blk)) {
            memory_manager_free(node_blk);
            return false;
        }
        if (!ext4_read_extent_node((const ext4_extent_header_t *)node_blk, out_buf, file_size, temp_blk)) {
            memory_manager_free(node_blk);
            return false;
        }
    }

    memory_manager_free(node_blk);
    return true;
}

/* Leser hele datastrømmen til en inode (velger automatisk ext4 extents eller ext2 blokker) */
static bool ext2_read_inode_data(const ext2_inode_t *inode, uint8_t *out_buf) {
    if (!inode || !out_buf) return false;
    uint32_t file_size = inode->i_size;
    if (file_size == 0) return true;

    uint8_t *temp_blk = (uint8_t *)(uintptr_t)memory_manager_allocate(g_ext2.block_size);
    if (!temp_blk) return false;

    /* 1. ext4 extent-tre */
    if ((inode->i_flags & EXT4_EXTENTS_FL) != 0) {
        const ext4_extent_header_t *eh = (const ext4_extent_header_t *)inode->i_block;
        bool ok = ext4_read_extent_node(eh, out_buf, file_size, temp_blk);
        memory_manager_free(temp_blk);
        return ok;
    }

    /* 2. Klassisk ext2/ext3 direkte (0..11) + enkelt indirekte (12) blokker */
    uint32_t total_blocks = (file_size + g_ext2.block_size - 1U) / g_ext2.block_size;
    uint32_t ptrs_per_blk = g_ext2.block_size / 4U;
    uint32_t *ind_table   = NULL;

    if (total_blocks > 12U && *(inode->i_block + 12) != 0) {
        ind_table = (uint32_t *)(uintptr_t)memory_manager_allocate(g_ext2.block_size);
        if (!ind_table || !ext2_read_block(*(inode->i_block + 12), (uint8_t *)(uintptr_t)ind_table)) {
            if (ind_table) memory_manager_free(ind_table);
            memory_manager_free(temp_blk);
            return false;
        }
    }

    for (uint32_t b = 0; b < total_blocks; b++) {
        uint32_t phys_blk = 0;
        if (b < 12U) {
            phys_blk = inode->i_block[b];
        } else if (ind_table != NULL && (b - 12U) < ptrs_per_blk) {
            phys_blk = ind_table[b - 12U];
        }

        uint32_t byte_off = b * g_ext2.block_size;
        uint32_t rem      = file_size - byte_off;
        uint32_t copy     = (rem < g_ext2.block_size) ? rem : g_ext2.block_size;

        if (phys_blk == 0) {
            for (uint32_t k = 0; k < copy; k++) *(out_buf + byte_off + k) = 0;
        } else {
            if (!ext2_read_block(phys_blk, temp_blk)) {
                if (ind_table) memory_manager_free(ind_table);
                memory_manager_free(temp_blk);
                return false;
            }
            for (uint32_t k = 0; k < copy; k++) {
                *(out_buf + byte_off + k) = *(temp_blk + k);
            }
        }
    }

    if (ind_table) memory_manager_free(ind_table);
    memory_manager_free(temp_blk);
    return true;
}

/* =======================================================================
 * COHAI-OS EXT2 / EXT3 / EXT4 FILESYSTEM DRIVER (DEL 3/3)
 * Fil: Kernel/Disk/ext2.c
 * DESCRIPTION: Sti-traversering og VFS-grensesnitt for ext2/ext3/ext4.
 * ======================================================================= */

static bool ext2_name_eq(const char *entry_name, uint8_t entry_len, const char *target) {
    if (!entry_name || !target) return false;
    uint8_t i = 0;
    while (i < entry_len && *(target + i) != '\0') {
        if (*(entry_name + i) != *(target + i)) return false;
        i++;
    }
    return (i == entry_len && *(target + i) == '\0');
}

/* Slår opp en hel sti (f.eks. "/bin/hello" eller "/") fra rot-inode 2 */
static uint32_t ext2_resolve_path(const char *rel_path, ext2_inode_t *out_inode) {
    if (!g_ext2.mounted || !rel_path) return 0;

    uint32_t curr_ino = EXT2_ROOT_INO;
    ext2_inode_t inode;
    if (!ext2_read_inode(curr_ino, &inode)) return 0;

    const char *p = rel_path;
    while (*p == '/') p++;

    if (*p == '\0') {
        if (out_inode) *out_inode = inode;
        return curr_ino;
    }

    char segment[8 * 16];
    while (*p != '\0') {
        int s = 0;
        while (*p != '\0' && *p != '/' && s < 127) {
            *(segment + s++) = *p++;
        }
        *(segment + s) = '\0';
        while (*p == '/') p++;

        if ((inode.i_mode & 0xF000U) != 0x4000U) {
            return 0; /* Ikke en mappe */
        }

        uint32_t dir_size = inode.i_size;
        if (dir_size == 0) return 0;

        uint8_t *dir_buf = (uint8_t *)(uintptr_t)memory_manager_allocate(dir_size);
        if (!dir_buf) return 0;

        if (!ext2_read_inode_data(&inode, dir_buf)) {
            memory_manager_free(dir_buf);
            return 0;
        }

        uint32_t offset = 0;
        uint32_t found_ino = 0;
        while (offset + 8 <= dir_size) {
            ext2_dir_entry_t *de = (ext2_dir_entry_t *)(dir_buf + offset);
            if (de->rec_len == 0) break;

            if (de->inode != 0 && ext2_name_eq(de->name, de->name_len, segment)) {
                found_ino = de->inode;
                break;
            }
            offset += de->rec_len;
        }

        memory_manager_free(dir_buf);
        if (found_ino == 0) return 0;

        curr_ino = found_ino;
        if (!ext2_read_inode(curr_ino, &inode)) return 0;
    }

    if (out_inode) *out_inode = inode;
    return curr_ino;
}

static uint8_t* ext2_vfs_read_file(void *fs_ctx, const char *rel_path) {
    (void)fs_ctx;
    ext2_inode_t inode;
    if (ext2_resolve_path(rel_path, &inode) == 0) return NULL;
    if ((inode.i_mode & 0xF000U) == 0x4000U || inode.i_size == 0) return NULL;

    uint32_t pages = (inode.i_size + 4095U) / 4096U;
    uint32_t alloc_bytes = pages * 4096U;

    uint8_t *buf = (uint8_t *)(uintptr_t)memory_manager_allocate(alloc_bytes);
    if (!buf) return NULL;
    for (uint32_t i = 0; i < alloc_bytes; i++) *(buf + i) = 0;

    if (!ext2_read_inode_data(&inode, buf)) {
        memory_manager_free(buf);
        return NULL;
    }
    return buf;
}

static uint8_t* ext2_vfs_read_file_pages(void *fs_ctx, const char *rel_path, uint32_t *out_pages) {
    (void)fs_ctx;
    if (out_pages) *out_pages = 0;

    ext2_inode_t inode;
    if (ext2_resolve_path(rel_path, &inode) == 0) return NULL;
    if ((inode.i_mode & 0xF000U) == 0x4000U || inode.i_size == 0) return NULL;

    uint32_t pages = (inode.i_size + 4095U) / 4096U;
    uint32_t alloc_bytes = pages * 4096U;

    uint8_t *buf = (uint8_t *)(uintptr_t)vmm_alloker_sammenhengende_sider(pages);
    if (!buf) return NULL;
    for (uint32_t i = 0; i < alloc_bytes; i++) *(buf + i) = 0;

    if (!ext2_read_inode_data(&inode, buf)) {
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)buf, (uint64_t)pages);
        return NULL;
    }

    if (out_pages) *out_pages = pages;
    return buf;
}

static int ext2_vfs_list_dir(void *fs_ctx, const char *rel_path, fs_dir_callback_t cb, void *ctx) {
    (void)fs_ctx;
    if (!cb) return -1;

    ext2_inode_t inode;
    if (ext2_resolve_path(rel_path, &inode) == 0) return -2;
    if ((inode.i_mode & 0xF000U) != 0x4000U) return -3;

    uint32_t dir_size = inode.i_size;
    if (dir_size == 0) return 0;

    uint8_t *dir_buf = (uint8_t *)(uintptr_t)memory_manager_allocate(dir_size);
    if (!dir_buf) return -4;

    if (!ext2_read_inode_data(&inode, dir_buf)) {
        memory_manager_free(dir_buf);
        return -5;
    }

    int count = 0;
    uint32_t offset = 0;
    char clean_name[8 * 16];

    while (offset + 8 <= dir_size) {
        ext2_dir_entry_t *de = (ext2_dir_entry_t *)(dir_buf + offset);
        if (de->rec_len == 0) break;

        if (de->inode != 0 && de->name_len > 0) {
            bool is_dot = (de->name_len == 1 && *(de->name + 0) == '.');
            bool is_dotdot = (de->name_len == 2 && *(de->name + 0) == '.' && *(de->name + 1) == '.');

            if (!is_dot && !is_dotdot) {
                uint8_t nlen = (de->name_len < 127) ? de->name_len : 127;
                for (uint8_t i = 0; i < nlen; i++) *(clean_name + i) = *(de->name + i);
                *(clean_name + nlen) = '\0';

                ext2_inode_t child_inode;
                uint8_t attr = 0;
                uint32_t fsize = 0;
                if (ext2_read_inode(de->inode, &child_inode)) {
                    if ((child_inode.i_mode & 0xF000U) == 0x4000U) attr = 0x10;
                    fsize = child_inode.i_size;
                } else if (de->file_type == EXT2_FT_DIR) {
                    attr = 0x10;
                }

                cb(clean_name, attr, fsize, ctx);
                count++;
            }
        }
        offset += de->rec_len;
    }

    memory_manager_free(dir_buf);
    return count;
}

static int ext2_vfs_file_size(void *fs_ctx, const char *rel_path) {
    (void)fs_ctx;
    ext2_inode_t inode;
    if (ext2_resolve_path(rel_path, &inode) == 0) return -1;
    return (int)inode.i_size;
}

static const fs_driver_t ext2_vfs_driver = {
    .name            = "EXT2/EXT4",
    .probe           = ext2_vfs_probe,
    .mount           = ext2_vfs_mount,
    .read_file       = ext2_vfs_read_file,
    .read_file_pages = ext2_vfs_read_file_pages,
    .write_file      = NULL,
    .list_dir        = ext2_vfs_list_dir,
    .make_dir        = NULL,
    .delete_file     = NULL,
    .delete_dir      = NULL,
    .file_size       = ext2_vfs_file_size,
    .format          = NULL
};

const fs_driver_t* ext2_get_vfs_driver(void) {
    return &ext2_vfs_driver;
}


