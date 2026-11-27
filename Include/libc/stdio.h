#ifndef _LIBC_STDIO_H
#define _LIBC_STDIO_H

#include "stddef.h"
#include "stdarg.h"
#include "stdint.h"

#define EOF (-1)

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

typedef struct _LIBC_FILE {
    char*    path;
    uint8_t* buf;
    size_t   size;
    size_t   cap;
    size_t   pos;
    int      readable;
    int      writable;
    int      dirty;
    int      eof;
    int      err;
    int      is_std;
} FILE;

extern FILE* stdin;
extern FILE* stdout;
extern FILE* stderr;

FILE*  fopen(const char* path, const char* mode);
size_t fread(void* ptr, size_t size, size_t nmemb, FILE* stream);
size_t fwrite(const void* ptr, size_t size, size_t nmemb, FILE* stream);
int    fseek(FILE* stream, long offset, int whence);
long   ftell(FILE* stream);
void   rewind(FILE* stream);
int    fflush(FILE* stream);
int    fclose(FILE* stream);
int    feof(FILE* stream);
int    ferror(FILE* stream);

int    fgetc(FILE* stream);
char*  fgets(char* s, int size, FILE* stream);
int    fputc(int c, FILE* stream);
int    fputs(const char* s, FILE* stream);
int    putchar(int c);
int    puts(const char* s);

int    vsnprintf(char* str, size_t size, const char* format, va_list ap);
int    snprintf(char* str, size_t size, const char* format, ...);
int    sprintf(char* str, const char* format, ...);
int    vprintf(const char* format, va_list ap);
int    printf(const char* format, ...);
int    fprintf(FILE* stream, const char* format, ...);

#endif /* _LIBC_STDIO_H */
