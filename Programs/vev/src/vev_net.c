#include "vev_net.h"
#include "user_net.h"

extern void* malloc(size_t bytes);
extern void  free(void* ptr);

static const char SCHEME_HTTP[]  = "http://";
static const char SCHEME_HTTPS[] = "https://";

/* Kjernens lavnivå returverdier (speiler network_manager.c) */
enum {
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

enum {
    PROG_CONNECTING = 25U,
    PROG_FETCHING   = 60U,
    PROG_DONE       = 100U,
    HEX_BASE        = 16U
};

static size_t net_strlen(const char* s) {
    size_t len = 0;
    if (!s) return 0;
    while (s[len] != '\0') len++;
    return len;
}

static void net_strcpy(char* dst, const char* src, size_t cap) {
    if (!dst || cap == 0) return;
    size_t i = 0;
    if (src) {
        while (src[i] != '\0' && (i + 1U) < cap) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static void net_strcat(char* dst, const char* src, size_t cap) {
    if (!dst || !src || cap == 0) return;
    size_t dlen = net_strlen(dst);
    if (dlen + 1U >= cap) return;
    net_strcpy(dst + dlen, src, cap - dlen);
}

static char net_tolower(char c) {
    if (c >= 'A' && c <= 'Z') return (char)(c + ('a' - 'A'));
    return c;
}

static bool net_starts_with_ci(const char* str, const char* prefix) {
    if (!str || !prefix) return false;
    for (size_t i = 0; prefix[i] != '\0'; i++) {
        if (str[i] == '\0') return false;
        if (net_tolower(str[i]) != net_tolower(prefix[i])) return false;
    }
    return true;
}

static bool net_contains_ci(const uint8_t* buf, uint32_t len, const char* needle) {
    size_t nlen = net_strlen(needle);
    if (!buf || !needle || nlen == 0 || len < nlen) return false;

    for (uint32_t i = 0; i <= (len - (uint32_t)nlen); i++) {
        bool match = true;
        for (size_t j = 0; j < nlen; j++) {
            if (net_tolower((char)buf[i + j]) != net_tolower(needle[j])) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

static void net_memzero(void* ptr, size_t bytes) {
    uint8_t* p = (uint8_t*)ptr;
    for (size_t i = 0; i < bytes; i++) p[i] = 0;
}

static vev_net_error_t net_map_kernel_error(int32_t code) {
    switch (code) {
        case KNET_ERR_NO_NIC:        return VEV_NET_ERR_NO_NIC_OR_NETSTACK;
        case KNET_ERR_DHCP:          return VEV_NET_ERR_DHCP_FAILED;
        case KNET_ERR_BAD_HOST:      return VEV_NET_ERR_INVALID_HOST;
        case KNET_ERR_NO_TLS_LIB:    return VEV_NET_ERR_TLS_MODULE_MISSING;
        case KNET_ERR_DNS:           return VEV_NET_ERR_DNS_FAILED;
        case KNET_ERR_TCP:           return VEV_NET_ERR_TCP_CONNECT_FAILED;
        case KNET_ERR_TLS_INIT:      return VEV_NET_ERR_TLS_INIT_FAILED;
        case KNET_ERR_TLS_HANDSHAKE: return VEV_NET_ERR_TLS_HANDSHAKE_FAILED;
        case KNET_ERR_TLS_WRITE:     return VEV_NET_ERR_TLS_WRITE_FAILED;
        case KNET_ERR_HTTPS_EMPTY:   return VEV_NET_ERR_HTTPS_EMPTY_RESPONSE;
        case KNET_ERR_HTTP_EMPTY:    return VEV_NET_ERR_HTTP_EMPTY_RESPONSE;
        default:                     return VEV_NET_ERR_UNKNOWN;
    }
}

const char* vev_net_error_string(vev_net_error_t err) {
    switch (err) {
        case VEV_NET_OK:                      return "OK";
        case VEV_NET_ERR_INVALID_ARGS:        return "Ugyldig URL eller parametre";
        case VEV_NET_ERR_NO_NIC_OR_NETSTACK:  return "Nettverkskort eller LIBNET mangler";
        case VEV_NET_ERR_DHCP_FAILED:         return "DHCP-konfigurasjon feilet";
        case VEV_NET_ERR_INVALID_HOST:        return "Ugyldig vertsnavn i URL";
        case VEV_NET_ERR_TLS_MODULE_MISSING:  return "LIBTLS-modul er ikke lastet i kjernen";
        case VEV_NET_ERR_DNS_FAILED:          return "DNS-oppslag feilet (fant ikke domenet)";
        case VEV_NET_ERR_TCP_CONNECT_FAILED:  return "TCP-tilkobling ble avvist eller tidsavbrutt";
        case VEV_NET_ERR_TLS_INIT_FAILED:     return "TLS-initialisering feilet";
        case VEV_NET_ERR_TLS_HANDSHAKE_FAILED:return "TLS-handtrykk feilet mot server";
        case VEV_NET_ERR_TLS_WRITE_FAILED:    return "Kunne ikke sende kryptert foresporsel";
        case VEV_NET_ERR_HTTPS_EMPTY_RESPONSE:return "TLS ok, men 0 bytes dekryptert HTTP-data mottatt";
        case VEV_NET_ERR_HTTP_EMPTY_RESPONSE: return "TCP ok, men 0 bytes HTTP-data mottatt";
        case VEV_NET_ERR_OUT_OF_MEMORY:       return "Ikke nok minne til mottaksbuffer";
        case VEV_NET_ERR_TOO_MANY_REDIRECTS:  return "For mange HTTP-omdirigeringer";
        default:                              return "Ukjent nettverksfeil";
    }
}

/* Henter HTTP-statuskode, finner body-offset og oppdager Transfer-Encoding: chunked */
static void net_parse_http_headers(const uint8_t* buf, uint32_t len, int32_t* out_status, uint32_t* out_body_offset, bool* out_is_chunked) {
    static const char TE_HDR[]  = "transfer-encoding:";
    static const char CHUNKED[] = "chunked";

    *out_status = 0;
    *out_body_offset = 0;
    *out_is_chunked = false;
    if (!buf || len == 0) return;

    uint32_t i = 0;
    while (i < len && buf[i] != ' ' && buf[i] != '\n') i++;
    if (i < len && buf[i] == ' ') {
        i++;
        int32_t code = 0;
        while (i < len && buf[i] >= '0' && buf[i] <= '9') {
            code = (code * 10) + (int32_t)(buf[i] - '0');
            i++;
        }
        *out_status = code;
    }

    uint32_t hdr_end = len;
    for (uint32_t pos = 0; pos < len; pos++) {
        if ((pos + 3U) < len &&
            buf[pos] == '\r' && buf[pos + 1U] == '\n' &&
            buf[pos + 2U] == '\r' && buf[pos + 3U] == '\n') {
            hdr_end = pos;
        *out_body_offset = pos + 4U;
        break;
            }
            if ((pos + 1U) < len && buf[pos] == '\n' && buf[pos + 1U] == '\n') {
                hdr_end = pos;
                *out_body_offset = pos + 2U;
                break;
            }
    }

    uint32_t line_start = 0;
    for (uint32_t pos = 0; pos <= hdr_end; pos++) {
        if (pos == hdr_end || buf[pos] == '\n') {
            uint32_t line_len = pos - line_start;
            if (line_len > (sizeof(TE_HDR) - 1U) &&
                net_starts_with_ci((const char*)(buf + line_start), TE_HDR)) {
                if (net_contains_ci(buf + line_start, line_len, CHUNKED)) {
                    *out_is_chunked = true;
                }
                }
                line_start = pos + 1U;
        }
    }
}
/* Dekoder HTTP/1.1 Transfer-Encoding: chunked direkte på plass i body-bufferet */
static uint32_t net_decode_chunked_inplace(uint8_t* body, uint32_t body_len) {
    if (!body || body_len == 0) return 0;

    uint32_t src = 0;
    uint32_t dst = 0;

    while (src < body_len) {
        while (src < body_len && (body[src] == '\r' || body[src] == '\n')) {
            src++;
        }
        if (src >= body_len) break;

        uint32_t chunk_size = 0;
        bool has_digits = false;
        while (src < body_len) {
            uint8_t c = body[src];
            if (c >= '0' && c <= '9') {
                chunk_size = (chunk_size * HEX_BASE) + (uint32_t)(c - '0');
                has_digits = true;
                src++;
            } else if (c >= 'a' && c <= 'f') {
                chunk_size = (chunk_size * HEX_BASE) + (uint32_t)(c - 'a' + 10U);
                has_digits = true;
                src++;
            } else if (c >= 'A' && c <= 'F') {
                chunk_size = (chunk_size * HEX_BASE) + (uint32_t)(c - 'A' + 10U);
                has_digits = true;
                src++;
            } else {
                break;
            }
        }

        if (!has_digits) {
            while (src < body_len) body[dst++] = body[src++];
            break;
        }

        while (src < body_len && body[src] != '\n') {
            src++;
        }
        if (src < body_len && body[src] == '\n') {
            src++;
        }

        if (chunk_size == 0) {
            break;
        }

        uint32_t avail = body_len - src;
        uint32_t to_copy = (chunk_size < avail) ? chunk_size : avail;
        for (uint32_t k = 0; k < to_copy; k++) {
            body[dst++] = body[src++];
        }
    }

    body[dst] = '\0';
    return dst;
}

/* Leser ut "Location:"-header ved 301/302/307/308-omdirigering */
static bool net_extract_location(const uint8_t* buf, uint32_t header_limit, char* out_loc, size_t loc_cap) {
    static const char LOC_HDR[] = "location:";
    const size_t hdr_len = sizeof(LOC_HDR) - 1U;

    if (!buf || !out_loc || loc_cap == 0) return false;
    *out_loc = '\0';

    uint32_t line_start = 0;
    for (uint32_t i = 0; i <= header_limit; i++) {
        if (i == header_limit || buf[i] == '\n') {
            uint32_t line_len = i - line_start;
            if (line_len > hdr_len && net_starts_with_ci((const char*)(buf + line_start), LOC_HDR)) {
                uint32_t val_pos = line_start + (uint32_t)hdr_len;
                while (val_pos < i && (buf[val_pos] == ' ' || buf[val_pos] == '\t')) val_pos++;

                size_t out_idx = 0;
                while (val_pos < i && buf[val_pos] != '\r' && buf[val_pos] != '\n' && (out_idx + 1U) < loc_cap) {
                    out_loc[out_idx++] = (char)buf[val_pos++];
                }
                out_loc[out_idx] = '\0';
                return (out_idx > 0);
            }
            line_start = i + 1U;
        }
    }
    return false;
}

/* Slår sammen nåværende base-URL med en relativ eller protokoll-relativ Location */
static void net_resolve_redirect_url(const char* base_url, const char* location, char* out_url, size_t cap) {
    if (net_starts_with_ci(location, SCHEME_HTTP) || net_starts_with_ci(location, SCHEME_HTTPS)) {
        net_strcpy(out_url, location, cap);
        return;
    }

    if (*location == '/' && *(location + 1) == '/') {
        const char* scheme = net_starts_with_ci(base_url, SCHEME_HTTPS) ? "https:" : "http:";
        net_strcpy(out_url, scheme, cap);
        net_strcat(out_url, location, cap);
        return;
    }

    char origin[VEV_NET_MAX_URL_LEN];
    net_strcpy(origin, base_url, sizeof(origin));

    size_t scheme_len = 0;
    if (net_starts_with_ci(origin, SCHEME_HTTPS)) scheme_len = sizeof(SCHEME_HTTPS) - 1U;
    else if (net_starts_with_ci(origin, SCHEME_HTTP)) scheme_len = sizeof(SCHEME_HTTP) - 1U;

    size_t slash_pos = scheme_len;
    while (origin[slash_pos] != '\0' && origin[slash_pos] != '/') slash_pos++;
    origin[slash_pos] = '\0';

    net_strcpy(out_url, origin, cap);
    if (*location != '/') net_strcat(out_url, "/", cap);
    net_strcat(out_url, location, cap);
}

static bool net_is_redirect_status(int32_t status) {
    return (status == VEV_NET_HTTP_MOVED_PERM ||
    status == VEV_NET_HTTP_FOUND ||
    status == VEV_NET_HTTP_TEMP_REDIRECT ||
    status == VEV_NET_HTTP_PERM_REDIRECT);
}

static bool net_attempt_chain(const char* start_url, vev_net_progress_cb_t progress_cb, vev_net_response_t* out_res) {
    char active_url[VEV_NET_MAX_URL_LEN];
    net_strcpy(active_url, start_url, sizeof(active_url));

    for (uint32_t hop = 0; hop <= VEV_NET_MAX_REDIRECTS; hop++) {
        vev_net_free_response(out_res);
        net_strcpy(out_res->final_url, active_url, sizeof(out_res->final_url));

        if (progress_cb) {
            bool is_tls = net_starts_with_ci(active_url, SCHEME_HTTPS);
            progress_cb(PROG_CONNECTING, is_tls ? "TLS Handshake og tilkobling..." : "Kobler til via HTTP...", active_url);
        }

        int32_t staged_len = unet_http_fetch(active_url);
        out_res->kernel_raw_code = staged_len;

        if (staged_len <= 0) {
            out_res->error = (staged_len == 0) ? VEV_NET_ERR_HTTP_EMPTY_RESPONSE : net_map_kernel_error(staged_len);
            net_strcpy(out_res->diag_msg, vev_net_error_string(out_res->error), sizeof(out_res->diag_msg));
            return false;
        }

        if (progress_cb) progress_cb(PROG_FETCHING, "Leser data fra kjernebuffer...", active_url);

        uint32_t alloc_size = (uint32_t)staged_len + 1U;
        uint8_t* buf = (uint8_t*)malloc(alloc_size);
        if (!buf) {
            out_res->error = VEV_NET_ERR_OUT_OF_MEMORY;
            net_strcpy(out_res->diag_msg, vev_net_error_string(out_res->error), sizeof(out_res->diag_msg));
            return false;
        }

        int32_t read_bytes = unet_http_read_staged(buf, alloc_size);
        if (read_bytes <= 0) {
            free(buf);
            out_res->kernel_raw_code = read_bytes;
            out_res->error = VEV_NET_ERR_HTTP_EMPTY_RESPONSE;
            net_strcpy(out_res->diag_msg, vev_net_error_string(out_res->error), sizeof(out_res->diag_msg));
            return false;
        }

        buf[read_bytes] = '\0';
        out_res->raw_data = buf;
        out_res->raw_len  = (uint32_t)read_bytes;

        bool is_chunked = false;
        net_parse_http_headers(out_res->raw_data, out_res->raw_len, &out_res->http_status, &out_res->body_offset, &is_chunked);

        if (is_chunked && out_res->body_offset < out_res->raw_len) {
            uint32_t encoded_body_len = out_res->raw_len - out_res->body_offset;
            uint32_t decoded_body_len = net_decode_chunked_inplace(out_res->raw_data + out_res->body_offset, encoded_body_len);
            out_res->raw_len = out_res->body_offset + decoded_body_len;
        }

        if (net_is_redirect_status(out_res->http_status)) {
            if (hop == VEV_NET_MAX_REDIRECTS) {
                out_res->error = VEV_NET_ERR_TOO_MANY_REDIRECTS;
                net_strcpy(out_res->diag_msg, vev_net_error_string(out_res->error), sizeof(out_res->diag_msg));
                return false;
            }

            char location[VEV_NET_MAX_URL_LEN];
            uint32_t hdr_limit = (out_res->body_offset > 0) ? out_res->body_offset : out_res->raw_len;
            if (net_extract_location(out_res->raw_data, hdr_limit, location, sizeof(location))) {
                char resolved[VEV_NET_MAX_URL_LEN];
                net_resolve_redirect_url(active_url, location, resolved, sizeof(resolved));
                net_strcpy(active_url, resolved, sizeof(active_url));
                continue;
            }
        }

        if (progress_cb) progress_cb(PROG_DONE, "Ferdig lastet", active_url);
        out_res->error = VEV_NET_OK;
        net_strcpy(out_res->diag_msg, vev_net_error_string(out_res->error), sizeof(out_res->diag_msg));
        return true;
    }

    return false;
}

bool vev_net_fetch_url(const char* input_url, vev_net_progress_cb_t progress_cb, vev_net_response_t* out_res) {
    if (!out_res) return false;
    net_memzero(out_res, sizeof(*out_res));

    if (!input_url || *input_url == '\0') {
        out_res->error = VEV_NET_ERR_INVALID_ARGS;
        net_strcpy(out_res->diag_msg, vev_net_error_string(out_res->error), sizeof(out_res->diag_msg));
        return false;
    }

    if (net_starts_with_ci(input_url, SCHEME_HTTP) || net_starts_with_ci(input_url, SCHEME_HTTPS)) {
        return net_attempt_chain(input_url, progress_cb, out_res);
    }

    char candidate[VEV_NET_MAX_URL_LEN];
    net_strcpy(candidate, SCHEME_HTTPS, sizeof(candidate));
    net_strcat(candidate, input_url, sizeof(candidate));

    if (net_attempt_chain(candidate, progress_cb, out_res)) {
        return true;
    }

    net_strcpy(candidate, SCHEME_HTTP, sizeof(candidate));
    net_strcat(candidate, input_url, sizeof(candidate));

    return net_attempt_chain(candidate, progress_cb, out_res);
}

void vev_net_free_response(vev_net_response_t* res) {
    if (!res) return;
    if (res->raw_data != NULL) {
        free(res->raw_data);
        res->raw_data = NULL;
    }
    res->raw_len = 0;
    res->body_offset = 0;
}
