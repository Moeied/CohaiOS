#ifndef _LIBC_STDLIB_H
#define _LIBC_STDLIB_H

#include "stddef.h"

void* malloc(size_t size);
void  free(void* ptr);
void* calloc(size_t nmemb, size_t size);
void* realloc(void* ptr, size_t size);

int           atoi(const char* nptr);
long          atol(const char* nptr);
long          strtol(const char* nptr, char** endptr, int base);
unsigned long strtoul(const char* nptr, char** endptr, int base);

int   abs(int j);
long  labs(long j);

void  exit(int status) __attribute__((noreturn));
void  abort(void) __attribute__((noreturn));

#endif /* _LIBC_STDLIB_H */
