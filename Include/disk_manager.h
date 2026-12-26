/* =======================================================================
 * FILE: Include/disk_manager.h
 * DESCRIPTION: Offisiell og stabil VFS-kontrakt for CohaiOS.
 *              Skjuler alle filsystemer (FAT32, ext2, NTFS) og bussdrivere
 *              (ATA, AHCI/SATA, NVMe) bak ett felles grensesnitt.
 * ======================================================================= */
#ifndef DISK_MANAGER_H
#define DISK_MANAGER_H

#include <stdint.h>
#include "driver_interface.h"

/* Oppstart og enhetsregistrering */
void init_disk_manager(void);
int  init_disk_manager_core(void);
void disk_manager_register_device(block_device_t *dev);
int  get_disk_manager_status(void);

/* Lavnivå blokk-I/O via disk_manager */
int disk_read_block(uint8_t drive_id, uint32_t block_num, uint8_t *buffer);
int disk_write_block(uint8_t drive_id, uint32_t block_num, const uint8_t *buffer);

/* Generelle, filsystem-agnostiske fil- og katalogtjenester */
uint8_t* read_file(const char *filename);
uint8_t* disk_read_program_pages(const char *filename, uint32_t *out_pages);
int      disk_read_file_range(const char *filename, uint32_t offset, uint8_t *out_buf, uint32_t len);
int      write_file(const char *filename, uint8_t *buffer, uint32_t size);
int      delete_file(const char *filename);
int      make_dir(const char *dirname);
int      delete_dir(const char *dirname);
int      file_exists(const char *filename);
int      file_size(const char *filename);

/* Kataloglisting (agnostisk callback for FAT32, ext2, NTFS) */
typedef void (*fs_dir_callback_t)(const char *name, uint8_t attr, uint32_t size_bytes, void *ctx);
typedef fs_dir_callback_t fat32_dir_callback_t; /* Bakoverkompatibel typedef */

int disk_list_directory(const char *dir_path, fs_dir_callback_t callback, void *ctx);
int fat32_list_directory(const char *dir_path, fat32_dir_callback_t callback, void *ctx);

int init_pci_storage_drivers(void);

/* Formatering og monteringskontroll */
int disk_format_partition(uint8_t drive_id, uint8_t part_index, const char *fs_type_name);

#endif /* DISK_MANAGER_H */
