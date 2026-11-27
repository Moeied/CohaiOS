#include "user_net.h"

bool unet_get_status(unet_status_t* out_status) {
    if (!out_status) return false;
    uint32_t ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(30), "b"(((uint64_t)(uintptr_t)out_status)) : "memory");
    return (ret != 0);
}

bool unet_dhcp_renew(void) {
    uint32_t ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(31) : "memory");
    return (ret != 0);
}

int32_t unet_ping(uint32_t target_ip, uint32_t timeout_ticks) {
    int32_t rtt = -1;
    asm volatile ("int $0x80" : "=a"(rtt) : "a"(32), "b"(target_ip), "c"(timeout_ticks) : "memory");
    return rtt;
}

int32_t unet_http_fetch(const char* url) {
    if (!url) return -1;
    int32_t ret = -1;
    asm volatile ("int $0x80"
    : "=a"(ret)
    : "a"(33), "b"(((uint64_t)(uintptr_t)url)), "c"(0ULL), "d"(0U)
    : "memory");
    return ret;
}

int32_t unet_http_read_staged(uint8_t* out_buf, uint32_t buf_cap) {
    if (!out_buf || buf_cap == 0) return -1;
    int32_t ret = -1;
    asm volatile ("int $0x80"
    : "=a"(ret)
    : "a"(34), "b"(((uint64_t)(uintptr_t)out_buf)), "c"(buf_cap)
    : "memory");
    return ret;
}

int32_t unet_http_get(const char* url, uint8_t* out_buf, uint32_t max_len) {
    if (!url || !out_buf || max_len < 2) return -1;
    int32_t ret = -1;
    asm volatile ("int $0x80"
    : "=a"(ret)
    : "a"(33), "b"(((uint64_t)(uintptr_t)url)), "c"(((uint64_t)(uintptr_t)out_buf)), "d"(max_len)
    : "memory");
    return ret;
}
