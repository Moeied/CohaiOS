/* Include/libwin.h */
#ifndef _LIBWIN_H
#define _LIBWIN_H

#include <stdint.h>

/* 👑 Returnerer 1 ved suksess, koordinatene hentes via broen */
int window_user_create(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel);

#endif
