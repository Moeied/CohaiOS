/* =======================================================================
 * COHAI-OS DEDIKERT FAT32 DRIVERMODULE
 * Fil: Kernel/Disk/fat32.c
 * DESCRIPTION: Håndterer filsystemets klynger og katalog-oppslag.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "disk_manager.h"
#include "memory_manager.h"
#include "disk_internal.h"

typedef struct {
    uint16_t reserved_sector_count;
    uint8_t  num_fats;
    uint32_t sectors_per_fat;
    uint32_t root_cluster;
    uint8_t  sectors_per_cluster;
} fat32_bpb_info_t;

typedef struct {
    char     name[11];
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
    uint32_t file_size_bytes;
} __attribute__((packed)) fat32_entry_t;

static fat32_bpb_info_t bpb;
static uint32_t fat32_start_partition_lba = 0;
static uint32_t data_start_sector = 0;
static int fat32_status = 0;

#define TARGET_DRIVE 0

static uint8_t *global_dir_buffer = NULL;
static uint8_t *global_file_buffer = NULL;
static uint8_t *global_delta_buffer = NULL;
static uint32_t cached_fat_sector = 0xFFFFFFFF;

extern int disk_read_block(uint8_t drive_id, uint32_t block_num, uint8_t *buffer);
extern int disk_write_block(uint8_t drive_id, uint32_t block_num, const uint8_t *buffer);

extern void* vmm_alloker_virtuelle_sider(uint64_t antall_sider);
extern void  vmm_frigjor_virtuelle_sider(void* start_vaddr, uint64_t antall_sider);

static uint32_t cluster_to_lba(uint32_t cluster) {
    if (cluster < 2) cluster = 2;
    return fat32_start_partition_lba + data_start_sector + ((cluster - 2) * bpb.sectors_per_cluster);
}

static uint32_t fat32_get_next_cluster(uint32_t current_cluster) {
    uint32_t fat_offset = current_cluster * 4;
    uint32_t fat_sector = fat32_start_partition_lba + bpb.reserved_sector_count + (fat_offset / 512);
    uint32_t ent_offset = fat_offset % 512;

    if (fat_sector != cached_fat_sector) {
        if (disk_read_block(TARGET_DRIVE, fat_sector, global_delta_buffer) != 0) {
            cached_fat_sector = 0xFFFFFFFF;
            return 0x0FFFFFFF;
        }
        cached_fat_sector = fat_sector;
    }
    return (*(uint32_t*)&global_delta_buffer[ent_offset]) & 0x0FFFFFFF;
}

static void dm_format_to_83(const char *src, char *dest) {
    for (int i = 0; i < 11; i++) dest[i] = ' ';
    if (!src) return;

    const char *clean_name = src;
    int last_slash = -1;
    for (int m = 0; src[m] != '\0'; m++) {
        if (src[m] == '/') last_slash = m;
    }
    if (last_slash != -1) {
        clean_name = &src[last_slash + 1];
    }

    int i = 0;
    while (clean_name[i] != '\0' && clean_name[i] != '.' && i < 8) {
        char c = clean_name[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        dest[i] = c;
        i++;
    }
    int dot_index = -1, k = 0;
    while (clean_name[k] != '\0') { if (clean_name[k] == '.') { dot_index = k; break; } k++; }
    if (dot_index != -1) {
        int ext_src_index = dot_index + 1;
        int dest_index = 8;
        while (clean_name[ext_src_index] != '\0' && dest_index < 11) {
            char c = clean_name[ext_src_index];
            if (c >= 'a' && c <= 'z') c -= 32;
            dest[dest_index] = c;
            ext_src_index++; dest_index++;
        }
    }
}

/* Søker gjennom ALLE klynger og sektorer i en katalog */
static fat32_entry_t *dm_find_entry_in_dir(uint32_t dir_start_cluster, const char *filename, uint32_t *out_entry_index, uint32_t *out_found_sector_lba) {
    char target_name[11];
    dm_format_to_83(filename, target_name);

    uint32_t current_cluster = (dir_start_cluster < 2) ? bpb.root_cluster : dir_start_cluster;

    while (current_cluster >= 2 && current_cluster < 0x0FFFFFF8) {
        uint32_t cluster_lba = cluster_to_lba(current_cluster);

        for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++) {
            uint32_t current_sector = cluster_lba + s;
            if (disk_read_block(TARGET_DRIVE, current_sector, global_dir_buffer) != 0) {
                return NULL;
            }

            fat32_entry_t *entries = (fat32_entry_t *)global_dir_buffer;
            for (int i = 0; i < 16; i++) {
                if (*(entries[i].name + 0) == 0x00) return NULL;
                if ((uint8_t)(*(entries[i].name + 0)) == 0xE5) continue;
                if (entries[i].attr == 0x0F || (entries[i].attr & 0x08)) continue;

                int match = 1;
                for (int j = 0; j < 11; j++) {
                    char disk_char = entries[i].name[j];
                    if (disk_char >= 'a' && disk_char <= 'z') disk_char -= 32;
                    if (disk_char != target_name[j]) { match = 0; break; }
                }

                if (match) {
                    if (out_entry_index) *out_entry_index = i;
                    if (out_found_sector_lba) *out_found_sector_lba = current_sector;
                    return &entries[i];
                }
            }
        }
        current_cluster = fat32_get_next_cluster(current_cluster);
    }
    return NULL;
}

/* Finner startklyngen for en eventuell undermappe (f.eks. "/Config/TEST.JPG") */
static uint32_t dm_resolve_directory_cluster(const char *filename) {
    uint32_t current_cluster = bpb.root_cluster;
    if (!filename || *filename != '/') return current_cluster;

    int pos = 1;
    while (filename[pos] != '\0') {
        int next_slash = -1;
        for (int i = pos; filename[i] != '\0'; i++) {
            if (filename[i] == '/') {
                next_slash = i;
                break;
            }
        }
        if (next_slash < 0) break; /* Resten er selve filnavnet */

        int len = next_slash - pos;
        if (len > 0) {
            char folder_name[16];
            if (len > 15) len = 15;
            for (int i = 0; i < len; i++) folder_name[i] = filename[pos + i];
            folder_name[len] = '\0';

            fat32_entry_t *dir_entry = dm_find_entry_in_dir(current_cluster, folder_name, NULL, NULL);
            if (dir_entry && (dir_entry->attr & 0x10)) {
                current_cluster = ((uint32_t)dir_entry->first_cluster_hi << 16) | dir_entry->first_cluster_lo;
            } else {
                return 0xFFFFFFFFU;
            }
        }
        pos = next_slash + 1;
    }

    return current_cluster;
}

/* =======================================================================
 * INTERNE DRIVER-PORTALER (Kalles via disk_manager.c sitt VFS)
 * ======================================================================= */

int init_fat32_driver(uint32_t start_lba) {
    fat32_start_partition_lba = start_lba;

    global_dir_buffer   = (uint8_t*)memory_manager_allocate(512);
    global_file_buffer  = (uint8_t*)memory_manager_allocate(512);
    global_delta_buffer = (uint8_t*)memory_manager_allocate(512);

    if (!global_dir_buffer || !global_file_buffer || !global_delta_buffer) {
        fat32_status = -4;
        return 0;
    }

    if (disk_read_block(TARGET_DRIVE, fat32_start_partition_lba, global_dir_buffer) != 0) {
        fat32_status = -3;
        return 0;
    }

    uint8_t *b = global_dir_buffer;
    bpb.reserved_sector_count = *(b + 14) | (*(b + 15) << 8);
    bpb.num_fats              = *(b + 16);
    bpb.sectors_per_cluster   = *(b + 13);
    bpb.sectors_per_fat       = *(b + 36) | (*(b + 37) << 8) |
    (*(b + 38) << 16) | (*(b + 39) << 24);
    bpb.root_cluster          = *(b + 44) | (*(b + 45) << 8) |
    (*(b + 46) << 16) | (*(b + 47) << 24);

    if (bpb.sectors_per_cluster == 0) {
        fat32_status = -5;
        return 0;
    }

    data_start_sector = bpb.reserved_sector_count + (bpb.num_fats * bpb.sectors_per_fat);
    fat32_status = 1;
    return 1;
}

uint8_t* fat32_read_file_internal(const char *filename) {
    if (fat32_status != 1 || !filename) return NULL;

    uint32_t dir_cluster = dm_resolve_directory_cluster(filename);
    if (dir_cluster == 0xFFFFFFFFU) return NULL;
    fat32_entry_t *entry = dm_find_entry_in_dir(dir_cluster, filename, NULL, NULL);
    if (!entry || entry->file_size_bytes == 0) return NULL;

    uint32_t size = entry->file_size_bytes;
    uint32_t pages_needed = (size + 4095) / 4096;
    uint32_t bytes_to_allocate = pages_needed * 4096;

    uint8_t *dynamic_buffer = (uint8_t *)memory_manager_allocate(bytes_to_allocate);
    if (!dynamic_buffer) return NULL;

    for (uint32_t i = 0; i < bytes_to_allocate; i++) dynamic_buffer[i] = 0;

    uint32_t current_cluster = ((uint32_t)entry->first_cluster_hi << 16) | entry->first_cluster_lo;
    uint32_t bytes_read = 0;
    uint32_t sector_size = 512;

    while (current_cluster >= 2 && current_cluster < 0x0FFFFFF8) {
        uint32_t cluster_lba = cluster_to_lba(current_cluster);

        for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++) {
            if (bytes_read >= size) break;

            uint32_t bytes_igjen = size - bytes_read;
            uint32_t bytes_dette_pass = (bytes_igjen > sector_size) ? sector_size : bytes_igjen;

            if (bytes_dette_pass == sector_size) {
                if (disk_read_block(TARGET_DRIVE, cluster_lba + s, dynamic_buffer + bytes_read) != 0) {
                    memory_manager_free(dynamic_buffer);
                    return NULL;
                }
            } else {
                if (disk_read_block(TARGET_DRIVE, cluster_lba + s, global_file_buffer) != 0) {
                    memory_manager_free(dynamic_buffer);
                    return NULL;
                }
                for (uint32_t b = 0; b < bytes_dette_pass; b++) {
                    dynamic_buffer[bytes_read + b] = global_file_buffer[b];
                }
            }
            bytes_read += bytes_dette_pass;
        }

        if (bytes_read >= size) break;
        current_cluster = fat32_get_next_cluster(current_cluster);
    }

    return dynamic_buffer;
}

uint8_t* fat32_read_file_pages(const char *filename, uint32_t *out_pages) {
    if (out_pages) *out_pages = 0;
    if (fat32_status != 1 || !filename || !out_pages) return NULL;

    uint32_t dir_cluster = dm_resolve_directory_cluster(filename);
    if (dir_cluster == 0xFFFFFFFFU) return NULL;
    fat32_entry_t *entry = dm_find_entry_in_dir(dir_cluster, filename, NULL, NULL);
    if (!entry || entry->file_size_bytes == 0) return NULL;

    uint32_t size = entry->file_size_bytes;
    uint32_t pages_needed = (size + 4095) / 4096;
    uint32_t total_bytes = pages_needed * 4096;

    extern uint64_t vmm_alloker_sammenhengende_sider(uint64_t antall_sider);
    extern void     vmm_frigjor_sammenhengende_sider(uint64_t start_addr, uint64_t antall_sider);
    uint8_t *page_buffer = (uint8_t *)(uintptr_t)vmm_alloker_sammenhengende_sider((uint64_t)pages_needed);
    if (!page_buffer) return NULL;

    /* Nullstill alle allokerte sider for å fjerne gammel søppeldata etter EOF */
    for (uint32_t i = 0; i < total_bytes; i++) {
        page_buffer[i] = 0;
    }

    uint32_t current_cluster = ((uint32_t)entry->first_cluster_hi << 16) | entry->first_cluster_lo;
    uint32_t bytes_read = 0;
    uint32_t sector_size = 512;

    while (current_cluster >= 2 && current_cluster < 0x0FFFFFF8) {
        uint32_t cluster_lba = cluster_to_lba(current_cluster);

        for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++) {
            if (bytes_read >= size) break;

            uint32_t bytes_igjen = size - bytes_read;
            uint32_t bytes_dette_pass = (bytes_igjen > sector_size) ? sector_size : bytes_igjen;

            /* Leser alltid trygt via global_file_buffer for å unngå alignment-/VMM-feil i rep insw */
            if (disk_read_block(TARGET_DRIVE, cluster_lba + s, global_file_buffer) != 0) {
                vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)page_buffer, (uint64_t)pages_needed);
                return NULL;
            }

            for (uint32_t b = 0; b < bytes_dette_pass; b++) {
                page_buffer[bytes_read + b] = global_file_buffer[b];
            }

            bytes_read += bytes_dette_pass;
        }

        if (bytes_read >= size) break;
        current_cluster = fat32_get_next_cluster(current_cluster);
    }

    *out_pages = pages_needed;
    return page_buffer;
}

int fat32_write_existing_file(const char *filename, const uint8_t *buffer, uint32_t size) {
    if (fat32_status != 1 || !filename || !buffer) return -1;

    uint32_t dir_cluster = dm_resolve_directory_cluster(filename);
    uint32_t entry_idx = 0;
    uint32_t found_sector_lba = 0;
    fat32_entry_t *entry = dm_find_entry_in_dir(dir_cluster, filename, &entry_idx, &found_sector_lba);
    if (!entry) return -2; /* Filen finnes ikke */

        uint32_t current_cluster = ((uint32_t)entry->first_cluster_hi << 16) | entry->first_cluster_lo;
    if (current_cluster < 2) return -3;

    uint32_t bytes_written = 0;
    uint32_t sector_size = 512;

    while (current_cluster >= 2 && current_cluster < 0x0FFFFFF8 && bytes_written < size) {
        uint32_t cluster_lba = cluster_to_lba(current_cluster);

        for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++) {
            for (uint32_t b = 0; b < sector_size; b++) {
                if (bytes_written < size) {
                    global_file_buffer[b] = buffer[bytes_written++];
                } else {
                    global_file_buffer[b] = 0; /* Nullstill resten av sektoren */
                }
            }
            if (disk_write_block(TARGET_DRIVE, cluster_lba + s, global_file_buffer) != 0) {
                return -4;
            }
            if (bytes_written >= size) break;
        }

        if (bytes_written >= size) break;
        current_cluster = fat32_get_next_cluster(current_cluster);
    }

    /* Oppdater filstørrelsen i riktig katalogsektor på disken */
    if (disk_read_block(TARGET_DRIVE, found_sector_lba, global_dir_buffer) != 0) return -6;
    fat32_entry_t *entries = (fat32_entry_t *)global_dir_buffer;
    entries[entry_idx].file_size_bytes = bytes_written;
    if (disk_write_block(TARGET_DRIVE, found_sector_lba, global_dir_buffer) != 0) return -7;

    return (int)bytes_written;
}

int fat32_list_directory_internal(const char *dir_path, fat32_dir_callback_t callback, void *ctx) {
    if (fat32_status != 1 || !callback) return -1;

    uint32_t dir_cluster = bpb.root_cluster;
    if (dir_path && *dir_path != '\0') {
        const char *p = dir_path;
        while (*p == '/') p++;

        while (*p != '\0') {
            char folder_name[16];
            int len = 0;
            while (p[len] != '\0' && p[len] != '/' && len < 15) {
                folder_name[len] = p[len];
                len++;
            }
            folder_name[len] = '\0';

            fat32_entry_t *dir_entry = dm_find_entry_in_dir(dir_cluster, folder_name, NULL, NULL);
            if (!dir_entry || !(dir_entry->attr & 0x10)) return -2;
            dir_cluster = ((uint32_t)dir_entry->first_cluster_hi << 16) | dir_entry->first_cluster_lo;
            if (dir_cluster < 2) dir_cluster = bpb.root_cluster;

            p += len;
            while (*p == '/') p++;
        }
    }

    int count = 0;
    uint32_t current_cluster = (dir_cluster < 2) ? bpb.root_cluster : dir_cluster;

    while (current_cluster >= 2 && current_cluster < 0x0FFFFFF8) {
        uint32_t cluster_lba = cluster_to_lba(current_cluster);

        for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++) {
            if (disk_read_block(TARGET_DRIVE, cluster_lba + s, global_dir_buffer) != 0) {
                return count;
            }

            fat32_entry_t *entries = (fat32_entry_t *)global_dir_buffer;
            for (int i = 0; i < 16; i++) {
                uint8_t first = (uint8_t)(*(entries[i].name + 0));
                if (first == 0x00) return count;
                if (first == 0xE5) continue;
                if (entries[i].attr == 0x0F || (entries[i].attr & 0x08)) continue;

                char clean[8 + 8];
                int pos = 0;
                for (int n = 0; n < 8 && *(entries[i].name + n) != ' '; n++) {
                    *(clean + pos++) = *(entries[i].name + n);
                }
                if (*(entries[i].name + 8) != ' ') {
                    *(clean + pos++) = '.';
                    for (int e = 8; e < 11 && *(entries[i].name + e) != ' '; e++) {
                        *(clean + pos++) = *(entries[i].name + e);
                    }
                }
                *(clean + pos) = '\0';

                callback(clean, entries[i].attr, entries[i].file_size_bytes, ctx);
                count++;
            }
        }
        current_cluster = fat32_get_next_cluster(current_cluster);
    }
    return count;
}


/* =======================================================================
 * FAT32 KLYNGEALLOKERING, SLETTING AV FILER OG OPPRETTELSE AV MAPPER
 * ======================================================================= */

static bool fat32_set_cluster(uint32_t cluster, uint32_t value) {
    if (cluster < 2) return false;
    uint32_t fat_offset = cluster * 4U;
    uint32_t sector_in_fat = fat_offset / 512U;
    uint32_t ent_offset = fat_offset % 512U;

    for (uint8_t f = 0; f < bpb.num_fats; f++) {
        uint32_t fat_sector = fat32_start_partition_lba + bpb.reserved_sector_count +
        (f * bpb.sectors_per_fat) + sector_in_fat;

        if (disk_read_block(TARGET_DRIVE, fat_sector, global_delta_buffer) != 0) {
            cached_fat_sector = 0xFFFFFFFF;
            return false;
        }

        uint32_t *entry_ptr = (uint32_t *)&global_delta_buffer[ent_offset];
        *entry_ptr = (*entry_ptr & 0xF0000000U) | (value & 0x0FFFFFFFU);

        if (disk_write_block(TARGET_DRIVE, fat_sector, global_delta_buffer) != 0) {
            cached_fat_sector = 0xFFFFFFFF;
            return false;
        }
    }

    cached_fat_sector = 0xFFFFFFFF;
    return true;
}

static uint32_t fat32_alloc_free_cluster(void) {
    uint32_t total_entries = (bpb.sectors_per_fat * 512U) / 4U;
    uint32_t start_c = (bpb.root_cluster >= 2) ? (bpb.root_cluster + 1U) : 3U;

    for (uint32_t c = start_c; c < total_entries; c++) {
        uint32_t val = fat32_get_next_cluster(c);
        if (val == 0x00000000U) {
            if (!fat32_set_cluster(c, 0x0FFFFFFFU)) return 0;

            /* Nullstill hele den nyallokerte klyngen på disken */
            for (int i = 0; i < 512; i++) global_file_buffer[i] = 0;
            uint32_t lba = cluster_to_lba(c);
            for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++) {
                if (disk_write_block(TARGET_DRIVE, lba + s, global_file_buffer) != 0) {
                    return 0;
                }
            }
            return c;
        }
    }
    return 0;
}

static void fat32_free_cluster_chain(uint32_t start_cluster) {
    uint32_t curr = start_cluster;
    while (curr >= 2 && curr < 0x0FFFFFF8U) {
        uint32_t next = fat32_get_next_cluster(curr);
        fat32_set_cluster(curr, 0x00000000U);
        curr = next;
    }
}

int fat32_delete_file(const char *filename) {
    if (fat32_status != 1 || !filename || *filename == '\0') return -1;

    uint32_t dir_cluster = dm_resolve_directory_cluster(filename);
    uint32_t entry_idx = 0;
    uint32_t found_sector_lba = 0;

    fat32_entry_t *entry = dm_find_entry_in_dir(dir_cluster, filename, &entry_idx, &found_sector_lba);
    if (!entry) return -2; /* Filen finnes ikke */
        if (entry->attr & 0x10) return -3; /* Er en mappe, ikke en fil */

            uint32_t first_cluster = ((uint32_t)entry->first_cluster_hi << 16) | entry->first_cluster_lo;
    if (first_cluster >= 2) {
        fat32_free_cluster_chain(first_cluster);
    }

    if (disk_read_block(TARGET_DRIVE, found_sector_lba, global_dir_buffer) != 0) return -4;
    fat32_entry_t *entries = (fat32_entry_t *)global_dir_buffer;
    entries[entry_idx].name[0] = (char)0xE5;
    if (disk_write_block(TARGET_DRIVE, found_sector_lba, global_dir_buffer) != 0) return -5;

    return 0;
}

int fat32_make_dir(const char *dirname) {
    if (fat32_status != 1 || !dirname || *dirname == '\0') return -1;

    uint32_t parent_cluster = dm_resolve_directory_cluster(dirname);
    if (dm_find_entry_in_dir(parent_cluster, dirname, NULL, NULL) != NULL) {
        return -2; /* Mappen finnes allerede */
    }

    uint32_t new_cluster = fat32_alloc_free_cluster();
    if (new_cluster < 2) return -3; /* Disk full */

        /* Opprett "." og ".." i den nye mappens første sektor */
        for (int i = 0; i < 512; i++) global_file_buffer[i] = 0;
        fat32_entry_t *dot_entries = (fat32_entry_t *)global_file_buffer;

    for (int i = 0; i < 11; i++) {
        dot_entries[0].name[i] = ' ';
        dot_entries[1].name[i] = ' ';
    }
    dot_entries[0].name[0] = '.';
    dot_entries[0].attr = 0x10;
    dot_entries[0].first_cluster_hi = (uint16_t)((new_cluster >> 16) & 0xFFFFU);
    dot_entries[0].first_cluster_lo = (uint16_t)(new_cluster & 0xFFFFU);

    uint32_t parent_dotdot = (parent_cluster == bpb.root_cluster) ? 0 : parent_cluster;
    dot_entries[1].name[0] = '.';
    dot_entries[1].name[1] = '.';
    dot_entries[1].attr = 0x10;
    dot_entries[1].first_cluster_hi = (uint16_t)((parent_dotdot >> 16) & 0xFFFFU);
    dot_entries[1].first_cluster_lo = (uint16_t)(parent_dotdot & 0xFFFFU);

    if (disk_write_block(TARGET_DRIVE, cluster_to_lba(new_cluster), global_file_buffer) != 0) {
        fat32_free_cluster_chain(new_cluster);
        return -4;
    }

    /* Finn ledig katalog-slot i foreldremappen */
    uint32_t curr = (parent_cluster < 2) ? bpb.root_cluster : parent_cluster;
    while (curr >= 2 && curr < 0x0FFFFFF8U) {
        uint32_t lba = cluster_to_lba(curr);
        for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++) {
            uint32_t sec = lba + s;
            if (disk_read_block(TARGET_DRIVE, sec, global_dir_buffer) != 0) {
                fat32_free_cluster_chain(new_cluster);
                return -5;
            }

            fat32_entry_t *entries = (fat32_entry_t *)global_dir_buffer;
            for (int i = 0; i < 16; i++) {
                uint8_t first = (uint8_t)entries[i].name[0];
                if (first == 0x00 || first == 0xE5) {
                    uint8_t *z = (uint8_t *)&entries[i];
                    for (uint32_t b = 0; b < sizeof(fat32_entry_t); b++) z[b] = 0;

                    dm_format_to_83(dirname, entries[i].name);
                    entries[i].attr = 0x10;
                    entries[i].first_cluster_hi = (uint16_t)((new_cluster >> 16) & 0xFFFFU);
                    entries[i].first_cluster_lo = (uint16_t)(new_cluster & 0xFFFFU);
                    entries[i].file_size_bytes = 0;

                    if (disk_write_block(TARGET_DRIVE, sec, global_dir_buffer) != 0) {
                        fat32_free_cluster_chain(new_cluster);
                        return -6;
                    }
                    return 0;
                }
            }
        }
        curr = fat32_get_next_cluster(curr);
    }

    fat32_free_cluster_chain(new_cluster);
    return -7; /* Ingen ledig slot i foreldremappen */
}

/* =======================================================================
 * VFS-ADAPTER FOR FAT32 (Kobler fat32.c til disk_manager sitt VFS)
 * ======================================================================= */

static bool fat32_vfs_probe(uint8_t drive_id, uint32_t part_lba) {
    uint8_t sec[16 * 32];
    if (disk_read_block(drive_id, part_lba, sec) != 0) return false;
    /* Sjekk FAT32 bootsektor-signatur (0x55AA) og "FAT32" på offset 82 */
    if (*(sec + 510) != 0x55 || *(sec + 511) != 0xAA) return false;
    return (*(sec + 82) == 'F' && *(sec + 83) == 'A' && *(sec + 84) == 'T' &&
    *(sec + 85) == '3' && *(sec + 86) == '2');
}

static bool fat32_vfs_mount(uint8_t drive_id, uint32_t part_lba) {
    (void)drive_id;
    return (init_fat32_driver(part_lba) == 1);
}

static uint8_t* fat32_vfs_read_file(void *fs_ctx, const char *rel_path) {
    (void)fs_ctx;
    return fat32_read_file_internal(rel_path);
}

static uint8_t* fat32_vfs_read_file_pages(void *fs_ctx, const char *rel_path, uint32_t *out_pages) {
    (void)fs_ctx;
    return fat32_read_file_pages(rel_path, out_pages);
}

int fat32_create_or_write_file(const char *filename, const uint8_t *buffer, uint32_t size) {
    if (fat32_status != 1 || !filename || (!buffer && size > 0)) return -1;
    extern uint64_t vmm_alloker_sammenhengende_sider(uint64_t antall_sider);
    extern void     vmm_frigjor_sammenhengende_sider(uint64_t start_addr, uint64_t antall_sider);
    uint8_t *dma_sec = (uint8_t *)(uintptr_t)vmm_alloker_sammenhengende_sider(1);
    if (!dma_sec) return -1;

    uint32_t dir_cluster = dm_resolve_directory_cluster(filename);
    uint32_t entry_idx = 0;
    uint32_t found_sector_lba = 0;
    fat32_entry_t *entry = dm_find_entry_in_dir(dir_cluster, filename, &entry_idx, &found_sector_lba);

    uint32_t first_cluster = 0;
    if (entry != NULL) {
        uint32_t old_cluster = ((uint32_t)entry->first_cluster_hi << 16) | entry->first_cluster_lo;
        if (old_cluster >= 2U) {
            fat32_free_cluster_chain(old_cluster);
        }
    } else {
        /* Opprett ny fil-entry i mappen */
        uint32_t curr = (dir_cluster < 2U) ? bpb.root_cluster : dir_cluster;
        bool created = false;
        while (curr >= 2U && curr < 0x0FFFFFF8U && !created) {
            uint32_t lba = cluster_to_lba(curr);
            for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++) {
                uint32_t sec = lba + s;
                if (disk_read_block(TARGET_DRIVE, sec, global_dir_buffer) != 0) { vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)dma_sec, 1); return -5; }
                fat32_entry_t *entries = (fat32_entry_t *)global_dir_buffer;
                for (int i = 0; i < 16; i++) {
                    uint8_t first = (uint8_t)entries[i].name[0];
                    if (first == 0x00 || first == 0xE5) {
                        uint8_t *z = (uint8_t *)&entries[i];
                        for (uint32_t b = 0; b < sizeof(fat32_entry_t); b++) z[b] = 0;
                        dm_format_to_83(filename, entries[i].name);
                        entries[i].attr = 0x20; /* ARCHIVE */
                        if (disk_write_block(TARGET_DRIVE, sec, global_dir_buffer) != 0) { vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)dma_sec, 1); return -6; }
                        found_sector_lba = sec;
                        entry_idx = (uint32_t)i;
                        created = true;
                        break;
                    }
                }
                if (created) break;
            }
            curr = fat32_get_next_cluster(curr);
        }
        if (!created) { vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)dma_sec, 1); return -7; }
    }

    uint32_t bytes_written = 0;
    uint32_t prev_cluster = 0;

    while (bytes_written < size) {
        uint32_t c = fat32_alloc_free_cluster();
        if (c < 2U) {
            if (first_cluster >= 2U) fat32_free_cluster_chain(first_cluster);
            { vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)dma_sec, 1); return -3; }
        }
        if (first_cluster == 0U) {
            first_cluster = c;
        } else {
            fat32_set_cluster(prev_cluster, c);
        }
        prev_cluster = c;

        uint32_t cluster_lba = cluster_to_lba(c);
        for (uint32_t s = 0; s < bpb.sectors_per_cluster; s++) {
            for (uint32_t b = 0; b < 512U; b++) {
                if (bytes_written < size) {
                    dma_sec[b] = buffer[bytes_written++];
                } else {
                    dma_sec[b] = 0;
                }
            }
            if (disk_write_block(TARGET_DRIVE, cluster_lba + s, dma_sec) != 0) {
                { vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)dma_sec, 1); return -4; }
            }
            if (bytes_written >= size) break;
        }
    }

    if (disk_read_block(TARGET_DRIVE, found_sector_lba, global_dir_buffer) != 0) { vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)dma_sec, 1); return -6; }
    fat32_entry_t *entries = (fat32_entry_t *)global_dir_buffer;
    entries[entry_idx].first_cluster_hi = (uint16_t)((first_cluster >> 16) & 0xFFFFU);
    entries[entry_idx].first_cluster_lo = (uint16_t)(first_cluster & 0xFFFFU);
    entries[entry_idx].file_size_bytes  = bytes_written;
    if (disk_write_block(TARGET_DRIVE, found_sector_lba, global_dir_buffer) != 0) { vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)dma_sec, 1); return -7; }

    vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)dma_sec, 1);
    return (int)bytes_written;
}

static int fat32_vfs_write_file(void *fs_ctx, const char *rel_path, const uint8_t *buf, uint32_t size) {
    (void)fs_ctx;
    return fat32_create_or_write_file(rel_path, buf, size);
}

static int fat32_vfs_list_dir(void *fs_ctx, const char *rel_path, fs_dir_callback_t cb, void *ctx) {
    (void)fs_ctx;
    return fat32_list_directory_internal(rel_path, cb, ctx);
}

static int fat32_vfs_make_dir(void *fs_ctx, const char *rel_path) {
    (void)fs_ctx;
    return fat32_make_dir(rel_path);
}

static int fat32_vfs_delete_file(void *fs_ctx, const char *rel_path) {
    (void)fs_ctx;
    return fat32_delete_file(rel_path);
}


static char     stream_cached_path[256];
static uint32_t stream_cached_start_cluster = 0;
static uint32_t stream_cached_file_size     = 0;
static uint32_t stream_cached_cur_cluster   = 0;
static uint32_t stream_cached_cur_offset    = 0;

static bool fat32_str_eq_path(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

int fat32_read_file_range(const char *rel_path, uint32_t offset, uint8_t *out_buf, uint32_t len) {
    if (fat32_status != 1 || !rel_path || !out_buf) return -1;
    if (len == 0U) return 0;

    if (offset == 0U || !fat32_str_eq_path(stream_cached_path, rel_path) || stream_cached_start_cluster < 2U) {
        uint32_t dir_cluster = dm_resolve_directory_cluster(rel_path);
        if (dir_cluster == 0xFFFFFFFFU) return -1;
        fat32_entry_t *entry = dm_find_entry_in_dir(dir_cluster, rel_path, NULL, NULL);
        if (!entry || entry->file_size_bytes == 0U) return -1;

        uint32_t sc = ((uint32_t)entry->first_cluster_hi << 16) | entry->first_cluster_lo;
        if (sc < 2U) return -1;

        int i = 0;
        while (rel_path[i] != '\0' && i < 255) {
            stream_cached_path[i] = rel_path[i];
            i++;
        }
        stream_cached_path[i]          = '\0';
        stream_cached_start_cluster  = sc;
        stream_cached_file_size      = entry->file_size_bytes;
        stream_cached_cur_cluster    = sc;
        stream_cached_cur_offset     = 0U;
    }

    if (offset >= stream_cached_file_size) return 0;
    if (offset + len > stream_cached_file_size) {
        len = stream_cached_file_size - offset;
    }

    uint32_t cluster_bytes = (uint32_t)bpb.sectors_per_cluster * 512U;
    if (cluster_bytes == 0U) return -1;

    uint32_t cur_cluster = stream_cached_cur_cluster;
    uint32_t cur_offset  = stream_cached_cur_offset;

    if (offset < cur_offset) {
        cur_cluster = stream_cached_start_cluster;
        cur_offset  = 0U;
    }

    while (cur_offset + cluster_bytes <= offset && cur_cluster >= 2U && cur_cluster < 0x0FFFFFF8U) {
        cur_cluster = fat32_get_next_cluster(cur_cluster);
        cur_offset += cluster_bytes;
    }

    uint32_t total_copied = 0U;
    while (total_copied < len && cur_cluster >= 2U && cur_cluster < 0x0FFFFFF8U) {
        uint32_t pos_in_file = offset + total_copied;
        uint32_t off_in_clus = pos_in_file - cur_offset;
        uint32_t sec_idx     = off_in_clus / 512U;
        uint32_t off_in_sec  = off_in_clus % 512U;
        uint32_t cluster_lba = cluster_to_lba(cur_cluster);

        for (uint32_t s = sec_idx; s < bpb.sectors_per_cluster && total_copied < len; s++) {
            if (disk_read_block(TARGET_DRIVE, cluster_lba + s, global_file_buffer) != 0) {
                return (total_copied > 0U) ? (int)total_copied : -1;
            }
            uint32_t start_b = (s == sec_idx) ? off_in_sec : 0U;
            uint32_t avail   = 512U - start_b;
            uint32_t take    = (len - total_copied < avail) ? (len - total_copied) : avail;
            for (uint32_t b = 0; b < take; b++) {
                out_buf[total_copied + b] = global_file_buffer[start_b + b];
            }
            total_copied += take;
        }

        if (total_copied < len) {
            cur_cluster = fat32_get_next_cluster(cur_cluster);
            cur_offset += cluster_bytes;
        }
    }

    stream_cached_cur_cluster = cur_cluster;
    stream_cached_cur_offset  = cur_offset;
    return (int)total_copied;
}

static int fat32_vfs_read_range(void *fs_ctx, const char *rel_path, uint32_t offset, uint8_t *out_buf, uint32_t len) {
    (void)fs_ctx;
    return fat32_read_file_range(rel_path, offset, out_buf, len);
}

int fat32_get_file_size(const char *rel_path) {
    if (fat32_status != 1 || !rel_path) return -1;
    uint32_t dir_cluster = dm_resolve_directory_cluster(rel_path);
    fat32_entry_t *entry = dm_find_entry_in_dir(dir_cluster, rel_path, NULL, NULL);
    if (!entry) return -1;
    return (int)entry->file_size_bytes;
}

static int fat32_vfs_file_size(void *fs_ctx, const char *rel_path) {
    (void)fs_ctx;
    return fat32_get_file_size(rel_path);
}

static const fs_driver_t fat32_vfs_driver = {
    .name            = "FAT32",
    .probe           = fat32_vfs_probe,
    .mount           = fat32_vfs_mount,
    .read_file       = fat32_vfs_read_file,
    .read_file_pages = fat32_vfs_read_file_pages,
    .read_range      = fat32_vfs_read_range,
    .write_file      = fat32_vfs_write_file,
    .list_dir        = fat32_vfs_list_dir,
    .make_dir        = fat32_vfs_make_dir,
    .delete_file     = fat32_vfs_delete_file,
    .delete_dir      = NULL,
    .file_size       = fat32_vfs_file_size,
    .format          = NULL
};

const fs_driver_t* fat32_get_vfs_driver(void) {
    return &fat32_vfs_driver;
}
