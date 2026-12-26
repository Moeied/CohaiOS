/* =======================================================================
 * FILE: LibSys/vev/vev_net.c
 * DESCRIPTION: Dynamisk HTTP/HTTPS- og URL-motor (/LibSys/VEV_NET.ELF).
 *              Støtter 2-stegs dynamisk bufferallokering (unet_http_fetch +
 *              unet_http_read_staged), chunked transfer-encoding og
 *              HTTP/HTTPS-omdirigeringer (301/302/307/308).
 * ======================================================================= */
#include "vev_engine.h"
#include "vev_mem.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

static vev_host_services_t* g_host = NULL;

static const char SCHEME_HTTP[]  = "http://";
static const char SCHEME_HTTPS[] = "https://";

enum {
    VEV_MAX_REDIRECTS   = 5U,
    VEV_HTTP_OK         = 200,
    VEV_HTTP_MOVED_PERM = 301,
    VEV_HTTP_FOUND      = 302,
    VEV_HTTP_TEMP_REDIR = 307,
    VEV_HTTP_PERM_REDIR = 308,
    HEX_BASE            = 16U,

    KNET_ERR_NO_NIC          = -2,
    KNET_ERR_DHCP            = -3,
    KNET_ERR_BAD_HOST        = -11,
    KNET_ERR_NO_TLS_LIB      = -12,
    KNET_ERR_DNS             = -20,
    KNET_ERR_TCP             = -22,
    KNET_ERR_TLS_INIT        = -30,
    KNET_ERR_TLS_HANDSHAKE   = -31,
    KNET_ERR_TLS_WRITE       = -40,
    KNET_ERR_HTTPS_EMPTY     = -41,
    KNET_ERR_HTTP_EMPTY      = -42
};

static size_t net_strlen(const char* s) {
    size_t len = 0U;
    if (!s) return 0U;
    while (*(s + len) != '\0') len++;
    return len;
}

static void net_strcpy(char* dst, const char* src, size_t cap) {
    if (!dst || cap == 0U) return;
    size_t i = 0U;
    if (src) {
        while (*(src + i) != '\0' && (i + 1U) < cap) {
            *(dst + i) = *(src + i);
            i++;
        }
    }
    *(dst + i) = '\0';
}

static void net_strcat(char* dst, const char* src, size_t cap) {
    if (!dst || !src || cap == 0U) return;
    size_t dlen = net_strlen(dst);
    size_t i = 0U;
    while (*(src + i) != '\0' && (dlen + i + 1U) < cap) {
        *(dst + dlen + i) = *(src + i);
        i++;
    }
    *(dst + dlen + i) = '\0';
}

static char net_tolower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static bool net_starts_with_ci(const char* s, const char* prefix) {
    if (!s || !prefix) return false;
    size_t i = 0U;
    while (*(prefix + i) != '\0') {
        if (*(s + i) == '\0' || net_tolower(*(s + i)) != net_tolower(*(prefix + i))) return false;
        i++;
    }
    return true;
}

static const char* net_diag_from_code(int32_t rc) {
    switch (rc) {
        case KNET_ERR_NO_NIC:        return "Ingen nettverksdriver funnet.";
        case KNET_ERR_DHCP:          return "DHCP-konfigurasjon feilet (ingen IP).";
        case KNET_ERR_BAD_HOST:      return "Ugyldig vertsnavn eller URL.";
        case KNET_ERR_NO_TLS_LIB:    return "LIBTLS.ELF mangler for HTTPS.";
        case KNET_ERR_DNS:           return "DNS-oppslag feilet (fant ikke domenet).";
        case KNET_ERR_TCP:           return "TCP-tilkobling avvist eller tidsavbrudd.";
        case KNET_ERR_TLS_INIT:      return "TLS 1.2 initialisering feilet.";
        case KNET_ERR_TLS_HANDSHAKE: return "TLS 1.2 handtrykk feilet.";
        case KNET_ERR_TLS_WRITE:     return "TLS kryptert sending feilet.";
        case KNET_ERR_HTTPS_EMPTY:   return "Tomt svar fra HTTPS-tjener.";
        case KNET_ERR_HTTP_EMPTY:    return "Tomt svar fra HTTP-tjener.";
        case -401:                   return "TLS: Tjeneren krevde ustottet cipher eller HelloRetryRequest.";
        case -402:                   return "TLS: Handshake-verifisering eller sertifikat feilet.";
        default: {
            static char diag_num_buf[64];
            if (rc <= -200 && rc > -300) {
                int32_t alert = -rc - 200;
                const char* pfx = "TLS Alert kode ";
                size_t p = 0U;
                while (pfx[p]) { diag_num_buf[p] = pfx[p]; p++; }
                if (alert >= 100) diag_num_buf[p++] = (char)('0' + (alert / 100) % 10);
                if (alert >= 10)  diag_num_buf[p++] = (char)('0' + (alert / 10) % 10);
                diag_num_buf[p++] = (char)('0' + (alert % 10));
                diag_num_buf[p] = '\0';
                return diag_num_buf;
            }
            const char* pfx = "Nettverksfeil kode -";
            size_t p = 0U;
            int32_t abs_rc = (rc < 0) ? -rc : rc;
            while (pfx[p]) { diag_num_buf[p] = pfx[p]; p++; }
            if (abs_rc >= 100) diag_num_buf[p++] = (char)('0' + (abs_rc / 100) % 10);
            if (abs_rc >= 10)  diag_num_buf[p++] = (char)('0' + (abs_rc / 10) % 10);
            diag_num_buf[p++] = (char)('0' + (abs_rc % 10));
            diag_num_buf[p] = '\0';
            return diag_num_buf;
        }
    }
}

static void net_parse_http_headers(const uint8_t* raw,
                                   uint32_t len,
                                   int32_t* out_status,
                                   uint32_t* out_body_offset,
                                   bool* out_chunked) {
    int32_t status = 200;
    uint32_t body_off = 0U;
    bool chunked = false;

    if (len >= 12U &&
        *(raw + 0) == 'H' && *(raw + 1) == 'T' && *(raw + 2) == 'T' && *(raw + 3) == 'P' && *(raw + 4) == '/') {
        uint32_t i = 5U;
        while (i < len && *(raw + i) != ' ' && *(raw + i) != '\r' && *(raw + i) != '\n') i++;
        while (i < len && *(raw + i) == ' ') i++;
        int32_t code = 0;
        while (i < len && *(raw + i) >= '0' && *(raw + i) <= '9') {
            code = (code * 10) + (int32_t)(*(raw + i) - '0');
            i++;
        }
        if (code > 0) status = code;

        for (uint32_t p = 0U; (p + 3U) < len; p++) {
            if (*(raw + p) == '\r' && *(raw + p + 1U) == '\n' && *(raw + p + 2U) == '\r' && *(raw + p + 3U) == '\n') {
                body_off = p + 4U;
                break;
            }
        }
        if (body_off == 0U) {
            for (uint32_t p = 0U; (p + 1U) < len; p++) {
                if (*(raw + p) == '\n' && *(raw + p + 1U) == '\n') {
                    body_off = p + 2U;
                    break;
                }
            }
        }

        uint32_t hlim = (body_off > 0U) ? body_off : len;
        for (uint32_t p = 0U; p < hlim; p++) {
            if (p == 0U || *(raw + p - 1U) == '\n') {
                if (net_starts_with_ci((const char*)(raw + p), "transfer-encoding:")) {
                    uint32_t q = p + 18U;
                    while (q < hlim && *(raw + q) != '\r' && *(raw + q) != '\n') {
                        if (net_starts_with_ci((const char*)(raw + q), "chunked")) {
                            chunked = true;
                            break;
                        }
                        q++;
                    }
                }
            }
        }
    }

    if (out_status)      *out_status = status;
    if (out_body_offset) *out_body_offset = body_off;
    if (out_chunked)     *out_chunked = chunked;
}

static uint32_t net_decode_chunked_inplace(uint8_t* buf, uint32_t len) {
    uint32_t src = 0U;
    uint32_t dst = 0U;

    while (src < len) {
        while (src < len && (*(buf + src) == '\r' || *(buf + src) == '\n' || *(buf + src) == ' ')) src++;
        if (src >= len) break;

        uint32_t chunk_sz = 0U;
        bool has_hex = false;
        while (src < len) {
            char c = (char)(*(buf + src));
            if (c >= '0' && c <= '9') {
                chunk_sz = (chunk_sz * HEX_BASE) + (uint32_t)(c - '0');
                has_hex = true;
            } else if (c >= 'a' && c <= 'f') {
                chunk_sz = (chunk_sz * HEX_BASE) + (uint32_t)(c - 'a' + 10);
                has_hex = true;
            } else if (c >= 'A' && c <= 'F') {
                chunk_sz = (chunk_sz * HEX_BASE) + (uint32_t)(c - 'A' + 10);
                has_hex = true;
            } else {
                break;
            }
            src++;
        }
        if (!has_hex) break;

        while (src < len && *(buf + src) != '\n') src++;
        if (src < len && *(buf + src) == '\n') src++;
        if (chunk_sz == 0U) break;

        uint32_t take = (src + chunk_sz <= len) ? chunk_sz : (len - src);
        for (uint32_t k = 0U; k < take; k++) {
            *(buf + dst++) = *(buf + src++);
        }
    }
    *(buf + dst) = 0U;
    return dst;
}

static bool net_extract_location(const uint8_t* raw, uint32_t hdr_len, char* out_loc, size_t cap) {
    if (!raw || !out_loc || cap == 0U) return false;
    *out_loc = '\0';
    for (uint32_t i = 0U; i < hdr_len; i++) {
        if (i == 0U || *(raw + i - 1U) == '\n') {
            if (net_starts_with_ci((const char*)(raw + i), "location:")) {
                uint32_t p = i + 9U;
                while (p < hdr_len && (*(raw + p) == ' ' || *(raw + p) == '\t')) p++;
                size_t k = 0U;
                while (p < hdr_len && *(raw + p) != '\r' && *(raw + p) != '\n' && (k + 1U) < cap) {
                    *(out_loc + k++) = (char)(*(raw + p++));
                }
                *(out_loc + k) = '\0';
                return (k > 0U);
            }
        }
    }
    return false;
}

static void net_resolve_redirect(const char* base_url, const char* loc, char* out, size_t cap) {
    if (net_starts_with_ci(loc, SCHEME_HTTP) || net_starts_with_ci(loc, SCHEME_HTTPS)) {
        net_strcpy(out, loc, cap);
        return;
    }
    if (loc[0] == '/' && loc[1] == '/') {
        const char* scheme = net_starts_with_ci(base_url, SCHEME_HTTPS) ? "https:" : "http:";
        net_strcpy(out, scheme, cap);
        net_strcat(out, loc, cap);
        return;
    }
    size_t scheme_len = net_starts_with_ci(base_url, SCHEME_HTTPS) ? 8U : 7U;
    size_t host_end = scheme_len;
    while (*(base_url + host_end) != '\0' && *(base_url + host_end) != '/') host_end++;

    size_t k = 0U;
    for (size_t i = 0U; i < host_end && (k + 1U) < cap; i++) *(out + k++) = *(base_url + i);
    if (*loc != '/') {
        if ((k + 1U) < cap) *(out + k++) = '/';
    }
    for (size_t i = 0U; *(loc + i) != '\0' && (k + 1U) < cap; i++) *(out + k++) = *(loc + i);
    *(out + k) = '\0';
}

static bool net_attempt_chain(const char* start_url,
                              vev_eng_progress_cb_t progress_cb,
                              uint8_t** out_body,
                              uint32_t* out_body_len,
                              int32_t*  out_http_status,
                              char*     out_final_url,
                              uint32_t  final_url_cap,
                              char*     out_diag_msg,
                              uint32_t  diag_cap) {
    char active_url[VEV_ENG_MAX_URL_LEN];
    net_strcpy(active_url, start_url, sizeof(active_url));

    for (uint32_t hop = 0U; hop <= VEV_MAX_REDIRECTS; hop++) {
        if (progress_cb) progress_cb(25U, "Kobler til tjener (HTTP/HTTPS)...", active_url);

int32_t total_len = g_host->http_fetch_fn(active_url);
if (total_len <= 0) {
if (out_diag_msg) net_strcpy(out_diag_msg, net_diag_from_code(total_len), diag_cap);
return false;
}
if (progress_cb) progress_cb(65U, "Leser nettsidedata...", active_url);
uint32_t alloc_sz = (uint32_t)total_len + 16U;
uint8_t* raw = (uint8_t*)g_host->malloc_fn(alloc_sz);
if (!raw) {
if (out_diag_msg) net_strcpy(out_diag_msg, "Tomt for bruker-RAM (malloc feilet)", diag_cap);
return false;
}
int32_t got = g_host->http_read_staged_fn(raw, alloc_sz);
if (got <= 0) {
g_host->free_fn(raw);
if (out_diag_msg) net_strcpy(out_diag_msg, "Tomt svar fra tjener.", diag_cap);
return false;
}
*(raw + got) = 0U;
int32_t  status   = 200;
uint32_t body_off = 0U;
bool     chunked  = false;
net_parse_http_headers(raw, (uint32_t)got, &status, &body_off, &chunked);
if (status == VEV_HTTP_MOVED_PERM || status == VEV_HTTP_FOUND ||
status == VEV_HTTP_TEMP_REDIR || status == VEV_HTTP_PERM_REDIR) {
char loc[VEV_ENG_MAX_URL_LEN];
uint32_t hlim = (body_off > 0U) ? body_off : (uint32_t)got;
if (net_extract_location(raw, hlim, loc, sizeof(loc))) {
char next_url[VEV_ENG_MAX_URL_LEN];
net_resolve_redirect(active_url, loc, next_url, sizeof(next_url));
g_host->free_fn(raw);
net_strcpy(active_url, next_url, sizeof(active_url));
continue;
}
}
uint32_t body_len = ((uint32_t)got > body_off) ? ((uint32_t)got - body_off) : 0U;
if (chunked && body_len > 0U) {
body_len = net_decode_chunked_inplace(raw + body_off, body_len);
}
if (body_len >= 2U && *(raw + body_off) == 0x1FU && *(raw + body_off + 1U) == 0x8BU) {
            g_host->free_fn(raw);
            if (out_diag_msg) net_strcpy(out_diag_msg, "Tjeneren sendte gzip-komprimert svar (ikke stottet enna).", diag_cap);
            return false;
        }
        if (body_len == 0U) {
            g_host->free_fn(raw);
            if (out_diag_msg) net_strcpy(out_diag_msg, "Tjeneren svarte med 0 bytes innhold (kun HTTP-header).", diag_cap);
            return false;
        }

        uint8_t* body_copy = (uint8_t*)g_host->malloc_fn(body_len + 1U);
if (!body_copy) {
g_host->free_fn(raw);
return false;
}
for (uint32_t b = 0U; b < body_len; b++) *(body_copy + b) = *(raw + body_off + b);
*(body_copy + body_len) = 0U;
g_host->free_fn(raw);
if (out_body)        *out_body = body_copy;
else                 g_host->free_fn(body_copy);
if (out_body_len)    *out_body_len = body_len;
if (out_http_status) *out_http_status = status;
if (out_final_url)   net_strcpy(out_final_url, active_url, final_url_cap);
if (out_diag_msg)    net_strcpy(out_diag_msg, "OK", diag_cap);
if (progress_cb)     progress_cb(100U, "Ferdig lastet", active_url);
return true;
}
if (out_diag_msg) net_strcpy(out_diag_msg, "For mange HTTP-omdirigeringer.", diag_cap);
return false;
}
static bool vev_net_impl_fetch(const char* input_url,
vev_eng_progress_cb_t progress_cb,
uint8_t** out_body,
uint32_t* out_body_len,
int32_t*  out_http_status,
char*     out_final_url,
uint32_t  final_url_cap,
char*     out_diag_msg,
uint32_t  diag_cap) {
if (!g_host || !g_host->malloc_fn || !g_host->free_fn ||
!g_host->http_fetch_fn || !g_host->http_read_staged_fn) return false;
if (!input_url || *input_url == '\0') return false;
if (net_starts_with_ci(input_url, SCHEME_HTTP) || net_starts_with_ci(input_url, SCHEME_HTTPS)) {
return net_attempt_chain(input_url, progress_cb, out_body, out_body_len,
out_http_status, out_final_url, final_url_cap, out_diag_msg, diag_cap);
}
static char candidate[VEV_ENG_MAX_URL_LEN];
    char https_diag[128];
    https_diag[0] = '\0';

    net_strcpy(candidate, SCHEME_HTTPS, sizeof(candidate));
    net_strcat(candidate, input_url, sizeof(candidate));
    if (net_attempt_chain(candidate, progress_cb, out_body, out_body_len,
                          out_http_status, out_final_url, final_url_cap, https_diag, sizeof(https_diag))) {
        if (out_diag_msg) net_strcpy(out_diag_msg, https_diag, diag_cap);
        return true;
    }
    net_strcpy(candidate, SCHEME_HTTP, sizeof(candidate));
    net_strcat(candidate, input_url, sizeof(candidate));
    if (net_attempt_chain(candidate, progress_cb, out_body, out_body_len,
                          out_http_status, out_final_url, final_url_cap, out_diag_msg, diag_cap)) {
        return true;
    }
    if (out_diag_msg && https_diag[0] != '\0') {
        net_strcpy(out_diag_msg, https_diag, diag_cap);
    }
    return false;
}

static vev_net_api_t g_net_api;
void* vev_net_init(void* host_ctx) {
    g_host = (typeof(g_host))host_ctx;
    g_net_api.fetch_url = vev_net_impl_fetch;
    return &g_net_api;
}
