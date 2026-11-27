#ifndef LIBAUDIO_CODEC_H
#define LIBAUDIO_CODEC_H

#include "libaudio.h"
#include <stdint.h>
#include <stdbool.h>

#define LIBAUDIO_CODEC_ABI_VERSION 1

typedef struct {
    uint32_t    abi_version;
    const char* format_name;

    /* Returnerer true hvis fagbiblioteket gjenkjenner filens magiske bytes */
    bool (*can_decode)(const uint8_t* data, uint32_t size);

    /* Dekoder lydfilen til ukomprimert PCM via injisert allokator */
    libaudio_clip_t* (*decode)(const uint8_t* data,
                               uint32_t size,
                               const libaudio_allocator_t* allocator);
} libaudio_codec_t;

/* Standard inngangspunkt som alle AUD_*.ELF fagbiblioteker eksporterer */
typedef bool (*libaudio_codec_init_fn)(libaudio_codec_t* out_codec);

#endif /* LIBAUDIO_CODEC_H */
