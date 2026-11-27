#ifndef FILESYSTEM_H
#define FILESYSTEM_H

#include <stdint.h>

/* FAT32 BIOS Parameter Block (BPB) struktur */
typedef struct __attribute__((packed)) {
    uint8_t  boot_jmp[3];
    uint8_t  oem_name[8];
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sector_count;
    uint8_t  num_fats;
    uint16_t root_entry_count;
    uint16_t total_sectors_16;
    uint8_t  media_type;
    uint16_t fat_size_16;
    uint16_t sectors_per_track;
    uint16_t num_heads;
    uint32_t hidden_sectors;
    uint32_t total_sectors_32;

    /* FAT32 spesifikke utvidelser */
    uint32_t fat_size_32;
    uint16_t ext_flags;
    uint16_t fs_version;
    uint32_t root_cluster;
    uint16_t fs_info_sector;
    uint16_t backup_boot_sector;
    uint8_t  reserved[12];
    uint8_t  drive_number;
    uint8_t  reserved1;
    uint8_t  boot_signature;
    uint32_t volume_id;
    uint8_t  volume_label[11];
    uint8_t  fs_type[8];
} fat32_bpb_t;

/* Standard 32-bytes FAT-katalogoppføring */
typedef struct __attribute__((packed)) {
    uint8_t  name[11];      /* 8 bytes navn + 3 bytes ending (F.eks "TEST    TXT") */
    uint8_t  attr;          /* Filattributter */
    uint8_t  nt_res;
    uint8_t  crt_time_ten;
    uint16_t crt_time;
    uint16_t crt_date;
    uint16_t lst_acc_date;
    uint16_t first_cluster_hi; /* Topp 16-bits av filens startklynge */
    uint16_t wrt_time;
    uint16_t wrt_date;
    uint16_t first_cluster_lo; /* Laveste 16-bits av filens startklynge */
    uint32_t file_size;        /* Filstørrelse i bytes */
} fat32_dir_entry_t;

/* Returverdi: 1 hvis filen inneholder "RED", 0 ellers */
int read_test_file(uint8_t *output_buffer);

/* Deklarasjoner av funksjonene */
void ata_read_sector(uint32_t lba, uint8_t *buffer);
void init_fs(void);
int disk_read_block(uint8_t drive_id, uint32_t lba, uint8_t *buffer);
int fs_read_file(const char *filename, uint8_t *output_buffer);
int fs_find_readme(void);
int fs_find_file(const char *filename);
int fs_load_file(const char *filename, uint8_t *output_buffer);
uint32_t fs_get_file_lba(const char *filename);

#endif
