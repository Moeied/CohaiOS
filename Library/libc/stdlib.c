#include "libc/stdlib.h"
#include "libc/string.h"
#include "libc/ctype.h"
#include "libc/stdint.h"
#include "user_fs.h"

extern int main(int argc, char** argv);

void* calloc(size_t nmemb, size_t size) {
    size_t total = nmemb * size;
    if (nmemb != 0 && total / nmemb != size) return NULL;
    void* ptr = malloc(total);
    if (ptr) memset(ptr, 0, total);
    return ptr;
}

void* realloc(void* ptr, size_t size) {
    if (!ptr) return malloc(size);
    if (size == 0) {
        free(ptr);
        return NULL;
    }
    void* new_ptr = malloc(size);
    if (!new_ptr) return NULL;
    memcpy(new_ptr, ptr, size);
    free(ptr);
    return new_ptr;
}

long strtol(const char* nptr, char** endptr, int base) {
    const char* s = nptr;
    while (isspace((unsigned char)*s)) s++;

    int neg = 0;
    if (*s == '-') {
        neg = 1;
        s++;
    } else if (*s == '+') {
        s++;
    }

    if ((base == 0 || base == 16) && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        s += 2;
    } else if (base == 0 && s[0] == '0') {
        base = 8;
        s++;
    } else if (base == 0) {
        base = 10;
    }

    long acc = 0;
    int any = 0;
    while (*s != '\0') {
        int digit = -1;
        if (*s >= '0' && *s <= '9') digit = *s - '0';
        else if (*s >= 'a' && *s <= 'z') digit = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'Z') digit = *s - 'A' + 10;

        if (digit < 0 || digit >= base) break;
        acc = acc * base + digit;
        any = 1;
        s++;
    }

    if (endptr != NULL) {
        *endptr = (char*)(any ? s : nptr);
    }
    return neg ? -acc : acc;
}

unsigned long strtoul(const char* nptr, char** endptr, int base) {
    return (unsigned long)strtol(nptr, endptr, base);
}

int atoi(const char* nptr) {
    return (int)strtol(nptr, NULL, 10);
}

long atol(const char* nptr) {
    return strtol(nptr, NULL, 10);
}

int abs(int j) {
    return (j < 0) ? -j : j;
}

long labs(long j) {
    return (j < 0) ? -j : j;
}

void exit(int status) {
    asm volatile ("int $0x80" : : "a"(10ULL), "b"((uint64_t)(int64_t)status) : "memory");
    while (1) {
        asm volatile ("pause");
    }
}

void abort(void) {
    exit(1);
}

void __libc_start_main(void) {
    static char cmd_buf[520];
    static char* argv_buf[32];
    int argc = 1;

    cmd_buf[0] = 'p'; cmd_buf[1] = 'r'; cmd_buf[2] = 'o'; cmd_buf[3] = 'g'; cmd_buf[4] = '\0';
    argv_buf[0] = cmd_buf;

    char tmp_path[] = {'/','T','M','P','/','C','M','D','L','I','N','E','.','T','X','T',0};
    int32_t sz = ufs_file_size(tmp_path);
    if (sz > 0) {
        uint32_t to_read = (sz < 500) ? (uint32_t)sz : 500U;
        int32_t rd = ufs_read_file(tmp_path, (uint8_t*)(cmd_buf + 8), to_read);
        if (rd > 0) {
            cmd_buf[8 + rd] = '\0';
            char* p = cmd_buf + 8;
            while (*p != '\0' && argc < 31) {
                while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
                if (*p == '\0') break;
                if (*p == '"') {
                    p++;
                    argv_buf[argc++] = p;
                    while (*p != '\0' && *p != '"') p++;
                    if (*p == '"') *p++ = '\0';
                } else {
                    argv_buf[argc++] = p;
                    while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
                    if (*p != '\0') *p++ = '\0';
                }
            }
        }
    }
    argv_buf[argc] = NULL;

    int ret = main(argc, argv_buf);
    exit(ret);
}
