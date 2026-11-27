#include "user_fs.h"

int ufs_list_dir(const char* path, ufs_entry_t* out_entries, uint32_t max_entries) {
    if (!path || !out_entries || max_entries == 0) return -1;
    int count = -1;
    asm volatile (
        "int $0x80"
        : "=a"(count)
        : "a"(40), "b"(((uint64_t)(uintptr_t)path)), "c"(((uint64_t)(uintptr_t)out_entries)), "d"(max_entries)
        : "memory"
    );
    return count;
}

int32_t ufs_file_size(const char* path) {
    if (!path) return -1;
    int32_t sz = -1;
    asm volatile ("int $0x80" : "=a"(sz) : "a"(41), "b"(((uint64_t)(uintptr_t)path)) : "memory");
    return sz;
}

int32_t ufs_read_file(const char* path, uint8_t* out_buf, uint32_t max_bytes) {
    if (!path || !out_buf || max_bytes == 0) return -1;
    int32_t bytes_read = -1;
    asm volatile (
        "int $0x80"
        : "=a"(bytes_read)
        : "a"(42), "b"(((uint64_t)(uintptr_t)path)), "c"(((uint64_t)(uintptr_t)out_buf)), "d"(max_bytes)
        : "memory"
    );
    return bytes_read;
}

bool ufs_make_dir(const char* path) {
    if (!path) return false;
    uint32_t ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(43), "b"(((uint64_t)(uintptr_t)path)) : "memory");
    return (ret != 0);
}

bool ufs_delete_file(const char* path) {
    if (!path) return false;
    uint32_t ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(44), "b"(((uint64_t)(uintptr_t)path)) : "memory");
    return (ret != 0);
}

bool ufs_write_file(const char* path, const uint8_t* data, uint32_t size) {
    if (!path || !data) return false;
    uint32_t ret = 0;
    asm volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(45), "b"(((uint64_t)(uintptr_t)path)), "c"(((uint64_t)(uintptr_t)data)), "d"(size)
        : "memory"
    );
    return (ret != 0);
}
