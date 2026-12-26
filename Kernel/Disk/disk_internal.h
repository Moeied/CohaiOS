/* =======================================================================
 * FILE: Kernel/Disk/disk_internal.h
 * DESCRIPTION: Privat internt VFS- og lagringsgrensesnitt kun for moduler
 *              inne i Kernel/Disk/ (disk_manager.c, fat32.c, ext2.c, ntfs.c).
 * ======================================================================= */
#ifndef DISK_INTERNAL_H
#define DISK_INTERNAL_H

#include <stdint.h>
#include <stdbool.h>
#include "disk_manager.h"

#define MAX_BLOCK_DEVICES   8
#define MAX_MOUNT_POINTS    16

/* Kontrakt som enhver filsystemdriver (FAT32, ext2-4, NTFS) må oppfylle */
typedef struct fs_driver {
    const char *name; /* F.eks. "FAT32", "EXT2", "NTFS" */

    /* Sjekker om partisjonen ved part_lba inneholder dette filsystemet */
    bool     (*probe)(uint8_t drive_id, uint32_t part_lba);

    /* Monterer partisjonen og klargjør driveren */
    bool     (*mount)(uint8_t drive_id, uint32_t part_lba);

    /* Fil- og katalogoperasjoner relativt til monteringspunktets rot */
    uint8_t* (*read_file)(void *fs_ctx, const char *rel_path);
    uint8_t* (*read_file_pages)(void *fs_ctx, const char *rel_path, uint32_t *out_pages);
    int      (*read_range)(void *fs_ctx, const char *rel_path, uint32_t offset, uint8_t *out_buf, uint32_t len);
    int      (*write_file)(void *fs_ctx, const char *rel_path, const uint8_t *buf, uint32_t size);
    int      (*list_dir)(void *fs_ctx, const char *rel_path, fs_dir_callback_t cb, void *ctx);
    int      (*make_dir)(void *fs_ctx, const char *rel_path);
    int      (*delete_file)(void *fs_ctx, const char *rel_path);
    int      (*delete_dir)(void *fs_ctx, const char *rel_path);
    int      (*file_size)(void *fs_ctx, const char *rel_path);

    /* Formaterer partisjonen med dette filsystemet */
    int      (*format)(uint8_t drive_id, uint32_t part_lba, uint32_t num_sectors);
} fs_driver_t;

/* Monteringspunkt i VFS-treet (f.eks. "/" på disk 0 part 0, "/disk2" på disk 1) */
typedef struct {
    bool               active;
    char               mount_path[4 * 8]; /* F.eks. "/" eller "/disk2" */
    uint8_t            drive_id;
    uint32_t           part_lba;
    uint32_t           num_sectors;
    const fs_driver_t *driver;
    void              *fs_ctx;
} vfs_mount_t;

/* Registrer en filsystemdriver hos disk_manager */
bool disk_internal_register_fs(const fs_driver_t *driver);

/* Hent FAT32-driverens VFS-tabell (implementert i fat32.c) */
const fs_driver_t* fat32_get_vfs_driver(void);
const fs_driver_t* ext2_get_vfs_driver(void);
const fs_driver_t* ntfs_get_vfs_driver(void);

/* Fremtidige filsystemdrivere (kobles på når ext2.c og ntfs.c legges til) */

#endif /* DISK_INTERNAL_H */
