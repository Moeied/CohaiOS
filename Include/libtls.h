/* =======================================================================
 * FILE: Include/libtls.h
 * DESCRIPTION: Uavhengig TLS 1.2-klientkontrakt for CohaiOS (LIBTLS.ELF).
 *              Bruker Transport- og Allocator-Injection slik at den er
 *              100 % frakoblet fra kjerne- og TCP-detaljer.
 * ======================================================================= */
#ifndef LIBTLS_H
#define LIBTLS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Allokator- og underliggende TCP-transport-injeksjon */
typedef void* (*libtls_alloc_fn)(uint64_t size);
typedef void     (*libtls_free_fn)(void* ptr);
typedef bool     (*libtls_tcp_send_fn)(const uint8_t* data, uint16_t len);
typedef uint32_t (*libtls_tcp_recv_fn)(uint8_t* out_buf, uint32_t max_len);
typedef void     (*libtls_poll_fn)(void);
typedef uint64_t (*libtls_ticks_fn)(void);
typedef int      (*libtls_tcp_state_fn)(void);

typedef struct {
    libtls_alloc_fn    alloc;
    libtls_free_fn     free;
    libtls_tcp_send_fn tcp_send;
    libtls_tcp_recv_fn tcp_recv;
    libtls_poll_fn     net_poll;
    libtls_ticks_fn    get_ticks;
    libtls_tcp_state_fn tcp_state;
    uint32_t           entropy_seed; /* F.eks. system_ticks ved oppstart */
} libtls_config_t;

/* TLS-tilstander */
#define TLS_STATE_INIT          0
#define TLS_STATE_HELLO_SENT    1
#define TLS_STATE_HANDSHAKE_OK  2
#define TLS_STATE_ESTABLISHED   3
#define TLS_STATE_ERROR        -1

typedef struct {
    bool     (*init)(const libtls_config_t* cfg);
    bool     (*connect)(const char* hostname);
    int32_t  (*write)(const uint8_t* data, uint32_t len);
    int32_t  (*read)(uint8_t* out_buf, uint32_t max_len);
    void     (*close)(void);
    int      (*get_state)(void);
} libtls_api_t;

/* Standard ELF-inngangspunkt for lib_loader */
bool libtls_hent_api(void* api_ptr);

#endif /* LIBTLS_H */
