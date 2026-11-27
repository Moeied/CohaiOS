#include "libc/string.h"
#include "libc/stdlib.h"
#include "libc/stdint.h"

size_t strlen(const char* s) {
    size_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0') n++;
    return n;
}

char* strcpy(char* dst, const char* src) {
    char* ret = dst;
    if (!dst || !src) return dst;
    while ((*dst++ = *src++) != '\0') {}
    return ret;
}

char* strncpy(char* dst, const char* src, size_t n) {
    size_t i = 0;
    if (!dst || !src) return dst;
    for (; i < n && src[i] != '\0'; i++) {
        dst[i] = src[i];
    }
    for (; i < n; i++) {
        dst[i] = '\0';
    }
    return dst;
}

int strcmp(const char* s1, const char* s2) {
    if (s1 == s2) return 0;
    if (!s1) return -1;
    if (!s2) return 1;
    while (*s1 && (*s1 == *s2)) {
        s1++;
        s2++;
    }
    return (int)((unsigned char)*s1) - (int)((unsigned char)*s2);
}

int strncmp(const char* s1, const char* s2, size_t n) {
    if (n == 0 || s1 == s2) return 0;
    if (!s1) return -1;
    if (!s2) return 1;
    while (n > 0 && *s1 && (*s1 == *s2)) {
        s1++;
        s2++;
        n--;
    }
    if (n == 0) return 0;
    return (int)((unsigned char)*s1) - (int)((unsigned char)*s2);
}

char* strcat(char* dst, const char* src) {
    char* ret = dst;
    if (!dst || !src) return dst;
    while (*dst != '\0') dst++;
    while ((*dst++ = *src++) != '\0') {}
    return ret;
}

char* strncat(char* dst, const char* src, size_t n) {
    char* ret = dst;
    if (!dst || !src) return dst;
    while (*dst != '\0') dst++;
    while (n > 0 && *src != '\0') {
        *dst++ = *src++;
        n--;
    }
    *dst = '\0';
    return ret;
}

char* strchr(const char* s, int c) {
    if (!s) return NULL;
    char ch = (char)c;
    while (*s != '\0') {
        if (*s == ch) return (char*)s;
        s++;
    }
    return (ch == '\0') ? (char*)s : NULL;
}

char* strrchr(const char* s, int c) {
    if (!s) return NULL;
    char ch = (char)c;
    const char* last = NULL;
    while (*s != '\0') {
        if (*s == ch) last = s;
        s++;
    }
    if (ch == '\0') return (char*)s;
    return (char*)last;
}

char* strstr(const char* haystack, const char* needle) {
    if (!haystack || !needle) return NULL;
    if (*needle == '\0') return (char*)haystack;
    size_t nlen = strlen(needle);
    for (; *haystack != '\0'; haystack++) {
        if (*haystack == *needle && strncmp(haystack, needle, nlen) == 0) {
            return (char*)haystack;
        }
    }
    return NULL;
}

char* strdup(const char* s) {
    if (!s) return NULL;
    size_t len = strlen(s) + 1U;
    char* copy = (char*)malloc(len);
    if (copy) memcpy(copy, s, len);
    return copy;
}

void* memcpy(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    if (!d || !s) return dst;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}

void* memmove(void* dst, const void* src, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    const uint8_t* s = (const uint8_t*)src;
    if (!d || !s || d == s || n == 0) return dst;
    if (d < s) {
        for (size_t i = 0; i < n; i++) d[i] = s[i];
    } else {
        for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];
    }
    return dst;
}

void* memset(void* dst, int c, size_t n) {
    uint8_t* d = (uint8_t*)dst;
    if (!d) return dst;
    uint8_t val = (uint8_t)c;
    for (size_t i = 0; i < n; i++) d[i] = val;
return dst;
}
int memcmp(const void* s1, const void* s2, size_t n) {
const uint8_t* a = (const uint8_t*)s1;
const uint8_t* b = (const uint8_t*)s2;
if (a == b || n == 0) return 0;
for (size_t i = 0; i < n; i++) {
if (a[i] != b[i]) return (int)a[i] - (int)b[i];
}
return 0;
}
