#ifndef USER_FS_H
#define USER_FS_H

#include <stdint.h>
#include <stdbool.h>

#define UFS_MAX_NAME 32

typedef struct {
    char     name[UFS_MAX_NAME];
    uint32_t size_bytes;
    bool     is_dir;
} ufs_entry_t;

/* Brukerland-funksjoner (implementert i Library/user_fs.c -> libufs.a) */
int      ufs_list_dir(const char* path, ufs_entry_t* out_entries, uint32_t max_entries);
int32_t  ufs_file_size(const char* path);
int32_t  ufs_read_file(const char* path, uint8_t* out_buf, uint32_t max_bytes);
bool     ufs_make_dir(const char* path);
bool     ufs_delete_file(const char* path);
bool     ufs_write_file(const char* path, const uint8_t* data, uint32_t size);

#endif /* USER_FS_H */
