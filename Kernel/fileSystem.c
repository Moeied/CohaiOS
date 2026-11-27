/* fileSystem.c */
#include "fileSystem.h"
#include "disk_manager.h"
#include <stdint.h>

typedef struct {
    char     name[11]; /* Rettet til et ordentlig 11-bytes array */
    uint8_t  attr;
    uint8_t  nt_res;
    uint8_t  crt_time_tenth;
    uint16_t crt_time;
    uint16_t crt_date;
    uint16_t lst_acc_date;
    uint16_t first_cluster_hi;
    uint16_t wrt_time;
    uint16_t wrt_date;
    uint16_t first_cluster_lo;
    uint32_t file_size;
} __attribute__((packed)) local_dir_entry_t;

static fat32_bpb_t bpb;
static uint32_t data_start_sector;
int fs_status = 0;

#define TARGET_DRIVE 1

/* Trygge, statiske sektorbuffere på nøyaktig 512 bytes hver plassert i kjerne-RAM */
static uint8_t global_dir_buffer[512] __attribute__((aligned(16)));

void init_fs(void) {
    if (disk_read_block(TARGET_DRIVE, 0, global_dir_buffer) != 0) {
        fs_status = -1;
        return;
    }

    fat32_bpb_t *disk_bpb = (fat32_bpb_t *)global_dir_buffer;
    bpb = *disk_bpb;
    data_start_sector = bpb.reserved_sector_count + (bpb.num_fats * bpb.fat_size_32);
    fs_status = 1;
}

static uint32_t cluster_to_lba(uint32_t cluster) {
    return data_start_sector + ((cluster - 2) * bpb.sectors_per_cluster);
}

static void format_to_83(const char *src, char *dest) {
    for (int i = 0; i < 11; i++) dest[i] = ' ';
    if (!src) return;
    int i = 0;
    while (src[i] != '\0' && src[i] != '.' && i < 8) {
        char c = src[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        dest[i] = c;
        i++;
    }
    int dot_index = -1;
    int k = 0;
    while (src[k] != '\0') {
        if (src[k] == '.') { dot_index = k; break; }
        k++;
    }
    if (dot_index != -1) {
        int ext_src_index = dot_index + 1;
        int dest_index = 8;
        while (src[ext_src_index] != '\0' && dest_index < 11) {
            char c = src[ext_src_index];
            if (c >= 'a' && c <= 'z') c -= 32;
            dest[dest_index] = c;
            ext_src_index++;
            dest_index++;
        }
    }
}

/*
 * FINNER DET NØYAKTIGE SEKTOR-NUMMERET (LBA) TIL EN FIL DYNAMISK
 */
uint32_t fs_get_file_lba(const char *filename) {
    char target_name[11];

    if (fs_status != 1) return 0;

    format_to_83(filename, target_name);

    uint32_t root_lba = cluster_to_lba(bpb.root_cluster);
    if (disk_read_block(TARGET_DRIVE, root_lba, global_dir_buffer) != 0) {
        return 0;
    }

    local_dir_entry_t *entries = (local_dir_entry_t *)global_dir_buffer;

    for (int i = 0; i < 16; i++) {
        if (entries[i].name[0] == 0x00) break;
        if ((uint8_t)entries[i].name[0] == 0xE5) continue;
        if (entries[i].attr == 0x0F) continue;
        if (entries[i].attr & 0x08) continue;

        int match = 1;
        for (int j = 0; j < 11; j++) {
            char disk_char = entries[i].name[j];
            if (disk_char >= 'a' && disk_char <= 'z') disk_char -= 32;
            if (disk_char != target_name[j]) {
                match = 0;
                break;
            }
        }

        if (match) {
            uint32_t file_cluster = ((uint32_t)entries[i].first_cluster_hi << 16) | entries[i].first_cluster_lo;
            return cluster_to_lba(file_cluster);
        }
    }

    return 0;
}
