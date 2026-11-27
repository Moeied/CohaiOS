#ifndef VEV_NET_H
#define VEV_NET_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* Protokoll- og bufferkonstanter (ingen magiske tall i logikken) */
enum {
    VEV_NET_MAX_URL_LEN         = 1024U,
    VEV_NET_MAX_REDIRECTS       = 5U,
    VEV_NET_MAX_DIAG_TEXT_LEN   = 128U,
    VEV_NET_HTTP_OK             = 200,
    VEV_NET_HTTP_MOVED_PERM     = 301,
    VEV_NET_HTTP_FOUND          = 302,
    VEV_NET_HTTP_TEMP_REDIRECT  = 307,
    VEV_NET_HTTP_PERM_REDIRECT  = 308
};

/* Strukturerte feilkoder for hele nettverkskjeden */
typedef enum {
    VEV_NET_OK = 0,
    VEV_NET_ERR_INVALID_ARGS,
    VEV_NET_ERR_NO_NIC_OR_NETSTACK,
    VEV_NET_ERR_DHCP_FAILED,
    VEV_NET_ERR_INVALID_HOST,
    VEV_NET_ERR_TLS_MODULE_MISSING,
    VEV_NET_ERR_DNS_FAILED,
    VEV_NET_ERR_TCP_CONNECT_FAILED,
    VEV_NET_ERR_TLS_INIT_FAILED,
    VEV_NET_ERR_TLS_HANDSHAKE_FAILED,
    VEV_NET_ERR_TLS_WRITE_FAILED,
    VEV_NET_ERR_HTTPS_EMPTY_RESPONSE,
    VEV_NET_ERR_HTTP_EMPTY_RESPONSE,
    VEV_NET_ERR_OUT_OF_MEMORY,
    VEV_NET_ERR_TOO_MANY_REDIRECTS,
    VEV_NET_ERR_UNKNOWN
} vev_net_error_t;

/* Valgfri fremdrifts-callback slik at UI kan oppdatere fremdriftslinje og status */
typedef void (*vev_net_progress_cb_t)(uint32_t percent, const char* status_text, const char* active_url);

/* Resultatstruktur fra et komplett HTTP/HTTPS-oppslag */
typedef struct {
    uint8_t*        raw_data;                       /* Allokert buffer med rå HTTP-respons (eies av kaller, må frigjøres med free()) */
    uint32_t        raw_len;                        /* Antall mottatte bytes (header + body) */
    uint32_t        body_offset;                    /* Byte-indeks der selve HTML/dokumentkroppen starter */
    int32_t         http_status;                    /* HTTP-statuskode (f.eks. 200, 404) */
    int32_t         kernel_raw_code;                /* Uendret returverdi fra kjernen for lavnivå feilsøking */
    vev_net_error_t error;                          /* Strukturert feilkode */
    char            final_url[VEV_NET_MAX_URL_LEN]; /* Endelig URL etter eventuelle omdirigeringer */
    char            diag_msg[VEV_NET_MAX_DIAG_TEXT_LEN]; /* Lesbar diagnosemelding */
} vev_net_response_t;

/* Hovedfunksjon for å hente en nettressurs (håndterer http/https-fallback og redirects) */
bool vev_net_fetch_url(const char* input_url, vev_net_progress_cb_t progress_cb, vev_net_response_t* out_res);

/* Frigjør allokert minne i en responsstruktur */
void vev_net_free_response(vev_net_response_t* res);

/* Returnerer lesbar feiltekst for en strukturert feilkode */
const char* vev_net_error_string(vev_net_error_t err);

#endif /* VEV_NET_H */
