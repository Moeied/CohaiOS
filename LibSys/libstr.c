/* =======================================================================
 * FILE: LibSys/libstr.c
 * DESCRIPTION: Frittstående, dynamisk strengbibliotek (LIBSTR.ELF).
 * ======================================================================= */
#include "libstr.h"

static size_t str_strlen(const char* str) {
    if (!str) return 0;
    size_t len = 0;
    while (str[len] != '\0') {
        len++;
    }
    return len;
}

static int str_strcmp(const char* s1, const char* s2) {
    if (s1 == s2) return 0;
    if (!s1) return -1;
    if (!s2) return 1;

    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return (int)(uint8_t)(*s1) - (int)(uint8_t)(*s2);
}

static int str_strncmp(const char* s1, const char* s2, size_t n) {
    if (n == 0 || s1 == s2) return 0;
    if (!s1) return -1;
    if (!s2) return 1;

    while (n > 0 && *s1 && (*s1 == *s2)) {
        s1++;
        s2++;
        n--;
    }
    if (n == 0) return 0;
    return (int)(uint8_t)(*s1) - (int)(uint8_t)(*s2);
}

static char* str_strcpy(char* dest, const char* src) {
    if (!dest || !src) return dest;
    char* d = dest;
    while ((*d++ = *src++) != '\0');
    return dest;
}

static char* str_strncpy(char* dest, const char* src, size_t n) {
    if (!dest || !src) return dest;
    size_t i = 0;
    for (; i < n && src[i] != '\0'; i++) {
        dest[i] = src[i];
    }
    for (; i < n; i++) {
        dest[i] = '\0';
    }
    return dest;
}

/* Overført fra Graphics/text.c (ktext_finn_streng) */
static const char* str_strstr(const char* haystack, const char* needle) {
    if (!haystack || !needle) return NULL;
    if (*needle == '\0') return haystack;

    for (; *haystack != '\0'; haystack++) {
        if (*haystack == *needle) {
            const char* h = haystack;
            const char* n = needle;
            while (*h != '\0' && *n != '\0' && *h == *n) {
                h++;
                n++;
            }
            if (*n == '\0') {
                return haystack;
            }
        }
    }
    return NULL;
}

static void str_utoa(uint32_t val, char* out_buf, uint32_t base) {
    if (!out_buf || base < 2 || base > 16) return;

    const char* digits = "0123456789ABCDEF";
    char temp[36];
    int i = 0;

    if (val == 0) {
        temp[i++] = '0';
    } else {
        while (val > 0 && i < 35) {
            temp[i++] = digits[val % base];
            val /= base;
        }
    }

    int out_idx = 0;
    for (int j = i - 1; j >= 0; j--) {
        out_buf[out_idx++] = temp[j];
    }
    out_buf[out_idx] = '\0';
}

static void str_itoa(int32_t val, char* out_buf, uint32_t base) {
    if (!out_buf || base < 2 || base > 16) return;

    if (val < 0 && base == 10) {
        out_buf[0] = '-';
        str_utoa((uint32_t)(-(val + 1)) + 1U, out_buf + 1, base);
    } else {
        str_utoa((uint32_t)val, out_buf, base);
    }
}

static int32_t str_atoi(const char* str) {
    if (!str) return 0;
    int32_t res = 0;
    int32_t sign = 1;

    while (*str == ' ' || *str == '\t' || *str == '\n') str++;

    if (*str == '-') {
        sign = -1;
        str++;
    } else if (*str == '+') {
        str++;
    }

    while (*str >= '0' && *str <= '9') {
        res = (res * 10) + (*str - '0');
        str++;
    }
    return res * sign;
}

bool libstr_init(libstr_interface_t* out_api) {
    if (!out_api) return false;

    out_api->abi_version = LIBSTR_ABI_VERSION;
    out_api->struct_size = sizeof(libstr_interface_t);
    out_api->strlen      = str_strlen;
    out_api->strcmp      = str_strcmp;
    out_api->strncmp     = str_strncmp;
    out_api->strcpy      = str_strcpy;
    out_api->strncpy     = str_strncpy;
    out_api->strstr      = str_strstr;
    out_api->utoa        = str_utoa;
    out_api->itoa        = str_itoa;
    out_api->atoi        = str_atoi;

    return true;
}
