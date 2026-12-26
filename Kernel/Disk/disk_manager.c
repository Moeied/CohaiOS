/* =======================================================================
 * COHAI-OS VIRTUAL FILE SYSTEM & STORAGE MANAGER (DEL 1/2)
 * Fil: Kernel/Disk/disk_manager.c
 * DESCRIPTION: Enerådende sjef over alle lagringsenheter (ATA, SATA, NVMe)
 *              og VFS-ruter mellom monteringspunkter og filsystemdrivere
 *              (FAT32, ext2-4, NTFS).
 * ======================================================================= */
#include "disk_manager.h"
#include "disk_internal.h"
#include "memory_manager.h"
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    uint8_t  boot_indicator;
    uint8_t  start_chs[3];
    uint8_t  partition_type;
    uint8_t  end_chs[3];
    uint32_t start_lba;
    uint32_t num_sectors;
} __attribute__((packed)) mbr_partition_t;

#define MAX_FS_DRIVERS 8

static int dm_status = 0;

/* Register over fysiske blokkenheter (drive_id 0..7) */
static block_device_t *block_devices[MAX_BLOCK_DEVICES];
static uint32_t        registered_device_count = 0;

/* Register over tilgjengelige filsystemdrivere (FAT32, ext2, NTFS, ...) */
static const fs_driver_t *fs_drivers[MAX_FS_DRIVERS];
static uint32_t           fs_driver_count = 0;

/* Register over monterte partisjoner */
static vfs_mount_t mounts[MAX_MOUNT_POINTS];
static uint32_t    mount_count = 0;

static uint8_t *mbr_buffer = NULL;

static bool vfs_str_eq(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

static uint32_t vfs_str_len(const char *s) {
    uint32_t n = 0;
    while (s && *(s + n) != '\0') n++;
    return n;
}

/* -----------------------------------------------------------------------
 * Enhets- og filsystemregistrering
 * ----------------------------------------------------------------------- */
void disk_manager_register_device(block_device_t *dev) {
    if (!dev) return;
    if (registered_device_count < MAX_BLOCK_DEVICES) {
        block_devices[registered_device_count++] = dev;
    }
}

bool disk_internal_register_fs(const fs_driver_t *driver) {
    if (!driver || !driver->probe || !driver->mount) return false;
    if (fs_driver_count >= MAX_FS_DRIVERS) return false;

    for (uint32_t i = 0; i < fs_driver_count; i++) {
        if (vfs_str_eq(fs_drivers[i]->name, driver->name)) {
            fs_drivers[i] = driver;
            return true;
        }
    }

    fs_drivers[fs_driver_count++] = driver;
    return true;
}

/* -----------------------------------------------------------------------
 * Lavnivå blokk-I/O (rutes til riktig fysisk enhet)
 * ----------------------------------------------------------------------- */
int disk_read_block(uint8_t drive_id, uint32_t block_num, uint8_t *buffer) {
    if (!buffer || drive_id >= registered_device_count) return -1;
    block_device_t *dev = block_devices[drive_id];
    if (!dev || !dev->read_sector) return -1;
    return dev->read_sector(drive_id, block_num, buffer);
}

int disk_write_block(uint8_t drive_id, uint32_t block_num, const uint8_t *buffer) {
    if (!buffer || drive_id >= registered_device_count) return -1;
    block_device_t *dev = block_devices[drive_id];
    if (!dev || !dev->write_sector) return -1;
    return dev->write_sector(drive_id, block_num, (uint8_t *)buffer);
}

int get_disk_manager_status(void) {
    return dm_status;
}

/* -----------------------------------------------------------------------
 * VFS Sti-oppslag: Finner riktig monteringspunkt og relativ sti
 * ----------------------------------------------------------------------- */
static const vfs_mount_t* vfs_resolve_mount(const char *full_path, const char **out_rel_path) {
    if (!full_path || mount_count == 0) return NULL;

    const vfs_mount_t *best = NULL;
    uint32_t best_len = 0;

    for (uint32_t i = 0; i < mount_count; i++) {
        if (!mounts[i].active) continue;
        const char *mp = mounts[i].mount_path;
        uint32_t mp_len = vfs_str_len(mp);

        if (mp_len == 1 && *(mp + 0) == '/') {
            if (best == NULL) {
                best = &mounts[i];
                best_len = 1;
            }
            continue;
        }

        bool prefix_match = true;
        for (uint32_t k = 0; k < mp_len; k++) {
            if (*(full_path + k) != *(mp + k)) {
                prefix_match = false;
                break;
            }
        }

        if (prefix_match && (*(full_path + mp_len) == '\0' || *(full_path + mp_len) == '/')) {
            if (mp_len > best_len) {
                best = &mounts[i];
                best_len = mp_len;
            }
        }
    }

    if (best && out_rel_path) {
        if (best_len == 1) {
            *out_rel_path = full_path;
        } else {
            const char *sub = full_path + best_len;
            *out_rel_path = (*sub == '\0') ? "/" : sub;
        }
    }

    return best;
}

/* =======================================================================
 * COHAI-OS VIRTUAL FILE SYSTEM & STORAGE MANAGER (DEL 2/2)
 * Fil: Kernel/Disk/disk_manager.c
 * ======================================================================= */

static void vfs_registrer_montering(const char *mount_path,
                                    uint8_t drive_id,
                                    uint32_t part_lba,
                                    uint32_t num_sectors,
                                    const fs_driver_t *driver) {
    if (mount_count >= MAX_MOUNT_POINTS || !driver) return;

    vfs_mount_t *m = &mounts[mount_count++];
    m->active      = true;
    m->drive_id    = drive_id;
    m->part_lba    = part_lba;
    m->num_sectors = num_sectors;
    m->driver      = driver;
    m->fs_ctx      = NULL;

    uint32_t i = 0;
    while (mount_path && *(mount_path + i) != '\0' && i < 31) {
        *(m->mount_path + i) = *(mount_path + i);
        i++;
    }
    *(m->mount_path + i) = '\0';
}

static void vfs_skann_enhet(uint8_t drive_id) {
    if (disk_read_block(drive_id, 0, mbr_buffer) != 0) return;

    mbr_partition_t *partitions = (mbr_partition_t *)(mbr_buffer + 446);
    bool har_partisjoner = false;

    for (int p = 0; p < 4; p++) {
        if (partitions[p].partition_type == 0 || partitions[p].num_sectors == 0) continue;
        har_partisjoner = true;

        uint32_t lba = partitions[p].start_lba;

        for (uint32_t d = 0; d < fs_driver_count; d++) {
            if (fs_drivers[d]->probe(drive_id, lba)) {
                if (fs_drivers[d]->mount(drive_id, lba)) {
                    if (mount_count == 0) {
                        vfs_registrer_montering("/", drive_id, lba, partitions[p].num_sectors, fs_drivers[d]);
                    } else {
                        char mp[4 * 8];
                        *(mp + 0) = '/'; *(mp + 1) = 'd'; *(mp + 2) = 'i';
                        *(mp + 3) = 's'; *(mp + 4) = 'k';
                        *(mp + 5) = (char)('0' + mount_count);
                        *(mp + 6) = '\0';
                        vfs_registrer_montering(mp, drive_id, lba, partitions[p].num_sectors, fs_drivers[d]);
                    }
                }
                break;
            }
        }
    }

    /* Støtt også u-partisjonerte disker ("superfloppy" / raw image) */
    if (!har_partisjoner) {
        for (uint32_t d = 0; d < fs_driver_count; d++) {
            if (fs_drivers[d]->probe(drive_id, 0)) {
                if (fs_drivers[d]->mount(drive_id, 0)) {
                    const char *mp = (mount_count == 0) ? "/" : "/disk1";
                    vfs_registrer_montering(mp, drive_id, 0, 0, fs_drivers[d]);
                }
                break;
            }
        }
    }
}

int init_disk_manager_core(void) {
    mount_count     = 0;
    fs_driver_count = 0;
    for (uint32_t i = 0; i < MAX_MOUNT_POINTS; i++) mounts[i].active = false;

    mbr_buffer = (uint8_t *)memory_manager_allocate(512);
    if (!mbr_buffer) {
        dm_status = -4;
        return 0;
    }

    /* 1. Registrer alle innebygde filsystemdrivere (FAT32 først, klar for ext2 og NTFS) */
    disk_internal_register_fs(fat32_get_vfs_driver());
    disk_internal_register_fs(ext2_get_vfs_driver());
    disk_internal_register_fs(ntfs_get_vfs_driver());
    /* Fremtidige filsystemdrivere kobles inn her:
     */

    /* 2. Skanner alle registrerte blokkenheter (ATA, AHCI/SATA, NVMe) */
    for (uint8_t dev_id = 0; dev_id < registered_device_count; dev_id++) {
        vfs_skann_enhet(dev_id);
    }

    if (mount_count == 0) {
        memory_manager_free(mbr_buffer);
        mbr_buffer = NULL;
        dm_status = -2;
        return 0;
    }

    dm_status = 1;
    return 1;
}

/* =======================================================================
 * OFFISIELLE VFS-PORTALER (Filsystem-agnostiske tjenester for hele OS-et)
 * ======================================================================= */

uint8_t* read_file(const char *filename) {
    if (dm_status != 1 || !filename) return NULL;
    const char *rel = NULL;
    const vfs_mount_t *m = vfs_resolve_mount(filename, &rel);
    if (!m || !m->driver || !m->driver->read_file) return NULL;
    return m->driver->read_file(m->fs_ctx, rel);
}

uint8_t* disk_read_program_pages(const char *filename, uint32_t *out_pages) {
    if (out_pages) *out_pages = 0;
    if (dm_status != 1 || !filename || !out_pages) return NULL;

    const char *rel = NULL;
    const vfs_mount_t *m = vfs_resolve_mount(filename, &rel);
    if (!m || !m->driver || !m->driver->read_file_pages) return NULL;

    uint8_t *buf = m->driver->read_file_pages(m->fs_ctx, rel, out_pages);
    if (!buf) *out_pages = 0;
    return buf;
}

int disk_read_file_range(const char *filename, uint32_t offset, uint8_t *out_buf, uint32_t len) {
    if (dm_status != 1 || !filename || !out_buf) return -1;
    if (len == 0U) return 0;
    const char *rel = NULL;
    const vfs_mount_t *m = vfs_resolve_mount(filename, &rel);
    if (!m || !m->driver || !m->driver->read_range) return -1;
    return m->driver->read_range(m->fs_ctx, rel, offset, out_buf, len);
}

int write_file(const char *filename, uint8_t *buffer, uint32_t size) {
    if (dm_status != 1 || !filename || !buffer) return -1;
    const char *rel = NULL;
    const vfs_mount_t *m = vfs_resolve_mount(filename, &rel);
    if (!m || !m->driver || !m->driver->write_file) return -1;
    return m->driver->write_file(m->fs_ctx, rel, buffer, size);
}

int delete_file(const char *filename) {
    if (dm_status != 1 || !filename) return -1;
    const char *rel = NULL;
    const vfs_mount_t *m = vfs_resolve_mount(filename, &rel);
    if (!m || !m->driver || !m->driver->delete_file) return -1;
    return m->driver->delete_file(m->fs_ctx, rel);
}

int make_dir(const char *dirname) {
    if (dm_status != 1 || !dirname) return -1;
    const char *rel = NULL;
    const vfs_mount_t *m = vfs_resolve_mount(dirname, &rel);
    if (!m || !m->driver || !m->driver->make_dir) return -1;
    return m->driver->make_dir(m->fs_ctx, rel);
}

int delete_dir(const char *dirname) {
    if (dm_status != 1 || !dirname) return -1;
    const char *rel = NULL;
    const vfs_mount_t *m = vfs_resolve_mount(dirname, &rel);
    if (!m || !m->driver || !m->driver->delete_dir) return -1;
    return m->driver->delete_dir(m->fs_ctx, rel);
}

int file_size(const char *filename) {
    if (dm_status != 1 || !filename) return -1;
    const char *rel = NULL;
    const vfs_mount_t *m = vfs_resolve_mount(filename, &rel);
    if (!m || !m->driver || !m->driver->file_size) return -1;
    return m->driver->file_size(m->fs_ctx, rel);
}

int file_exists(const char *filename) {
    return (file_size(filename) >= 0) ? 1 : 0;
}

int disk_list_directory(const char *dir_path, fs_dir_callback_t callback, void *ctx) {
    if (dm_status != 1 || !dir_path || !callback) return -1;
    const char *rel = NULL;
    const vfs_mount_t *m = vfs_resolve_mount(dir_path, &rel);
    if (!m || !m->driver || !m->driver->list_dir) return -1;
    return m->driver->list_dir(m->fs_ctx, rel, callback, ctx);
}

/* Bakoverkompatibel wrapper slik at syscalls.c ikke trenger rekompilering */
int fat32_list_directory(const char *dir_path, fat32_dir_callback_t callback, void *ctx) {
    return disk_list_directory(dir_path, callback, ctx);
}

int disk_format_partition(uint8_t drive_id, uint8_t part_index, const char *fs_type_name) {
    if (!fs_type_name || drive_id >= registered_device_count || part_index >= 4) return -1;

    const fs_driver_t *target_driver = NULL;
    for (uint32_t d = 0; d < fs_driver_count; d++) {
        if (vfs_str_eq(fs_drivers[d]->name, fs_type_name)) {
            target_driver = fs_drivers[d];
            break;
        }
    }
    if (!target_driver || !target_driver->format) return -2;

    if (disk_read_block(drive_id, 0, mbr_buffer) != 0) return -3;
    mbr_partition_t *partitions = (mbr_partition_t *)(mbr_buffer + 446);
    if (partitions[part_index].partition_type == 0 || partitions[part_index].num_sectors == 0) {
        return -4;
    }

    return target_driver->format(drive_id, partitions[part_index].start_lba, partitions[part_index].num_sectors);
}


