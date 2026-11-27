#include "libc/stdio.h"
#include "libc/stdlib.h"
#include "libc/string.h"
#include "libc/stdint.h"
#include "user_fs.h"

extern void widget_textbox_print(const char* tekst);
extern void io_refresh_screen(void);

static FILE g_stdin_file  = { NULL, NULL, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
static FILE g_stdout_file = { NULL, NULL, 0, 0, 0, 0, 1, 0, 0, 0, 2 };
static FILE g_stderr_file = { NULL, NULL, 0, 0, 0, 0, 1, 0, 0, 0, 3 };

FILE* stdin  = &g_stdin_file;
FILE* stdout = &g_stdout_file;
FILE* stderr = &g_stderr_file;

static void stdio_console_write(const char* data, size_t len) {
    if (!data || len == 0) return;
    char chunk[256];
    size_t off = 0;
    while (off < len) {
        size_t n = len - off;
        if (n > sizeof(chunk) - 1U) n = sizeof(chunk) - 1U;
        memcpy(chunk, data + off, n);
        chunk[n] = '\0';
        widget_textbox_print(chunk);
        off += n;
    }
    io_refresh_screen();
}

FILE* fopen(const char* path, const char* mode) {
    if (!path || !mode) return NULL;

    int r = 0, w = 0, plus = 0, trunc = 0, append = 0;
    for (const char* m = mode; *m != '\0'; m++) {
        if (*m == 'r') r = 1;
        else if (*m == 'w') { w = 1; trunc = 1; }
        else if (*m == 'a') { w = 1; append = 1; }
        else if (*m == '+') plus = 1;
    }
    if (plus) { r = 1; w = 1; }
    if (!r && !w) return NULL;

    int32_t existing_sz = ufs_file_size(path);
    if (r && !w && existing_sz < 0) {
        return NULL;
    }

    FILE* f = (FILE*)calloc(1, sizeof(FILE));
    if (!f) return NULL;

    f->path = strdup(path);
    if (!f->path) {
        free(f);
        return NULL;
    }
    f->readable = r;
    f->writable = w;

    if (!trunc && existing_sz > 0) {
        size_t cap = (size_t)existing_sz + 256U;
        f->buf = (uint8_t*)malloc(cap);
        if (!f->buf) {
            free(f->path);
            free(f);
            return NULL;
        }
        int32_t rd = ufs_read_file(path, f->buf, (uint32_t)existing_sz);
        f->size = (rd > 0) ? (size_t)rd : 0U;
        f->cap = cap;
        f->pos = append ? f->size : 0U;
    } else {
        f->cap = 512U;
        f->buf = (uint8_t*)calloc(1, f->cap);
        if (!f->buf) {
            free(f->path);
            free(f);
            return NULL;
        }
        f->size = 0U;
        f->pos = 0U;
        if (trunc) f->dirty = 1;
    }

    return f;
}

size_t fread(void* ptr, size_t size, size_t nmemb, FILE* stream) {
    if (!ptr || !stream || !stream->readable || size == 0 || nmemb == 0) return 0;
    if (stream->is_std) return 0;

    size_t total = size * nmemb;
    if (stream->pos >= stream->size) {
        stream->eof = 1;
        return 0;
    }
    size_t avail = stream->size - stream->pos;
    if (total > avail) {
        total = avail;
        stream->eof = 1;
    }
    memcpy(ptr, stream->buf + stream->pos, total);
    stream->pos += total;
    return total / size;
}

size_t fwrite(const void* ptr, size_t size, size_t nmemb, FILE* stream) {
    if (!ptr || !stream || !stream->writable || size == 0 || nmemb == 0) return 0;
    size_t total = size * nmemb;

    if (stream->is_std) {
        stdio_console_write((const char*)ptr, total);
        return nmemb;
    }

    size_t needed = stream->pos + total;
    if (needed + 1U > stream->cap) {
        size_t new_cap = (stream->cap == 0) ? 512U : stream->cap;
        while (new_cap < needed + 1U) new_cap *= 2U;
        uint8_t* nb = (uint8_t*)realloc(stream->buf, new_cap);
        if (!nb) {
            stream->err = 1;
            return 0;
        }
        stream->buf = nb;
        stream->cap = new_cap;
    }

    memcpy(stream->buf + stream->pos, ptr, total);
    stream->pos += total;
    if (stream->pos > stream->size) stream->size = stream->pos;
    stream->dirty = 1;
    return nmemb;
}

int fseek(FILE* stream, long offset, int whence) {
    if (!stream || stream->is_std) return -1;
    long base = 0;
    if (whence == SEEK_SET) base = 0;
    else if (whence == SEEK_CUR) base = (long)stream->pos;
    else if (whence == SEEK_END) base = (long)stream->size;
    else return -1;

    long target = base + offset;
    if (target < 0) return -1;
    stream->pos = (size_t)target;
    stream->eof = 0;
    return 0;
}

long ftell(FILE* stream) {
    if (!stream || stream->is_std) return -1L;
    return (long)stream->pos;
}

void rewind(FILE* stream) {
    if (stream) {
        stream->pos = 0;
        stream->eof = 0;
        stream->err = 0;
    }
}

int fflush(FILE* stream) {
    if (!stream) return 0;
    if (stream->is_std) {
        io_refresh_screen();
        return 0;
    }
    if (stream->writable && stream->dirty && stream->path) {
        if (!ufs_write_file(stream->path, stream->buf ? stream->buf : (const uint8_t*)"", (uint32_t)stream->size)) {
            stream->err = 1;
            return EOF;
        }
        stream->dirty = 0;
    }
    return 0;
}

int fclose(FILE* stream) {
    if (!stream) return EOF;
    if (stream->is_std) return 0;
    int rc = fflush(stream);
    if (stream->buf) free(stream->buf);
    if (stream->path) free(stream->path);
    free(stream);
    return rc;
}

int feof(FILE* stream) {
    return stream ? stream->eof : 1;
}

int ferror(FILE* stream) {
    return stream ? stream->err : 1;
}

int fgetc(FILE* stream) {
    unsigned char ch = 0;
    if (fread(&ch, 1, 1, stream) != 1) return EOF;
    return (int)ch;
}

char* fgets(char* s, int size, FILE* stream) {
    if (!s || size <= 0 || !stream) return NULL;
    int i = 0;
    while (i + 1 < size) {
        int c = fgetc(stream);
        if (c == EOF) break;
        s[i++] = (char)c;
        if (c == '\n') break;
    }
    if (i == 0) return NULL;
    s[i] = '\0';
    return s;
}

int fputc(int c, FILE* stream) {
    unsigned char ch = (unsigned char)c;
    if (fwrite(&ch, 1, 1, stream) != 1) return EOF;
    return (int)ch;
}

int fputs(const char* s, FILE* stream) {
    if (!s || !stream) return EOF;
    size_t len = strlen(s);
    if (fwrite(s, 1, len, stream) != len) return EOF;
    return 0;
}

int putchar(int c) {
    return fputc(c, stdout);
}

int puts(const char* s) {
    if (fputs(s, stdout) == EOF) return EOF;
    if (putchar('\n') == EOF) return EOF;
    return 0;
}

static void fmt_emit_char(char* out, size_t cap, size_t* pos, char c) {
    if (out && cap > 0 && (*pos + 1U) < cap) {
out[*pos] = c;
}
(*pos)++;
}
static void fmt_emit_str(char* out, size_t cap, size_t* pos, const char* s, int width, int zero_pad) {
if (!s) s = "(null)";
int len = (int)strlen(s);
char pad = zero_pad ? '0' : ' ';
for (int i = len; i < width; i++) fmt_emit_char(out, cap, pos, pad);
for (int i = 0; i < len; i++) fmt_emit_char(out, cap, pos, s[i]);
}
static void fmt_emit_uint(char* out, size_t cap, size_t* pos, uint64_t val, uint32_t base, int upper, int width, int zero_pad) {
char buf[32];
int idx = 0;
const char* digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
if (val == 0) {
buf[idx++] = '0';
} else {
while (val > 0 && idx < 31) {
buf[idx++] = digits[val % base];
val /= base;
}
}
char pad = zero_pad ? '0' : ' ';
for (int i = idx; i < width; i++) fmt_emit_char(out, cap, pos, pad);
while (idx > 0) fmt_emit_char(out, cap, pos, buf[--idx]);
}
int vsnprintf(char* str, size_t size, const char* format, va_list ap) {
size_t pos = 0;
if (!format) {
if (str && size > 0) str[0] = '\0';
return 0;
}
for (const char* p = format; *p != '\0'; p++) {
if (*p != '%') {
fmt_emit_char(str, size, &pos, *p);
continue;
}
p++;
if (*p == '\0') break;
if (*p == '%') {
fmt_emit_char(str, size, &pos, '%');
continue;
}
int zero_pad = 0;
if (*p == '0') {
zero_pad = 1;
p++;
}
int width = 0;
while (*p >= '0' && *p <= '9') {
width = width * 10 + (*p - '0');
p++;
}
int is_long = 0;
while (*p == 'l') {
is_long++;
p++;
}
switch (*p) {
case 'c': {
char c = (char)va_arg(ap, int);
fmt_emit_char(str, size, &pos, c);
break;
}
case 's': {
const char* s = va_arg(ap, const char*);
fmt_emit_str(str, size, &pos, s, width, 0);
break;
}
case 'd':
case 'i': {
int64_t v = is_long ? va_arg(ap, int64_t) : (int64_t)va_arg(ap, int);
if (v < 0) {
fmt_emit_char(str, size, &pos, '-');
uint64_t uv = (uint64_t)(-(v + 1)) + 1ULL;
fmt_emit_uint(str, size, &pos, uv, 10, 0, (width > 0) ? (width - 1) : 0, zero_pad);
} else {
fmt_emit_uint(str, size, &pos, (uint64_t)v, 10, 0, width, zero_pad);
}
break;
}
case 'u': {
uint64_t v = is_long ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
fmt_emit_uint(str, size, &pos, v, 10, 0, width, zero_pad);
break;
}
case 'x': {
uint64_t v = is_long ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
fmt_emit_uint(str, size, &pos, v, 16, 0, width, zero_pad);
break;
}
case 'X': {
uint64_t v = is_long ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned int);
fmt_emit_uint(str, size, &pos, v, 16, 1, width, zero_pad);
break;
}
case 'p': {
uintptr_t ptr = (uintptr_t)va_arg(ap, void*);
fmt_emit_str(str, size, &pos, "0x", 0, 0);
fmt_emit_uint(str, size, &pos, (uint64_t)ptr, 16, 0, 16, 1);
break;
}
default:
fmt_emit_char(str, size, &pos, '%');
fmt_emit_char(str, size, &pos, *p);
break;
}
}
if (str && size > 0) {
size_t term = (pos < size) ? pos : (size - 1U);
str[term] = '\0';
}
return (int)pos;
}
int snprintf(char* str, size_t size, const char* format, ...) {
va_list ap;
va_start(ap, format);
int ret = vsnprintf(str, size, format, ap);
va_end(ap);
return ret;
}
int sprintf(char* str, const char* format, ...) {
va_list ap;
va_start(ap, format);
int ret = vsnprintf(str, (size_t)0x7FFFFFFF, format, ap);
va_end(ap);
return ret;
}
int vfprintf(FILE* stream, const char* format, va_list ap) {
char buf[1024];
int len = vsnprintf(buf, sizeof(buf), format, ap);
if (len > 0) {
size_t wlen = ((size_t)len < sizeof(buf)) ? (size_t)len : (sizeof(buf) - 1U);
fwrite(buf, 1, wlen, stream);
}
return len;
}
int fprintf(FILE* stream, const char* format, ...) {
va_list ap;
va_start(ap, format);
int ret = vfprintf(stream, format, ap);
va_end(ap);
return ret;
}
int vprintf(const char* format, va_list ap) {
return vfprintf(stdout, format, ap);
}
int printf(const char* format, ...) {
va_list ap;
va_start(ap, format);
int ret = vfprintf(stdout, format, ap);
va_end(ap);
return ret;
}
