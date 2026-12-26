/* =======================================================================
 * FILE: LibSys/vev/vev_html.c
 * DESCRIPTION: Dynamisk HTML/DOM- og Script-parser (/LibSys/VEV_HTML.ELF).
 * ======================================================================= */
#include "vev_engine.h"
#include "vev_mem.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

static vev_host_services_t* g_host = NULL;

#define VEV_ESC_STYLE       '\x01'
#define VEV_STYLE_RESET     'R'
#define VEV_STYLE_H1        '1'
#define VEV_STYLE_H2        '2'
#define VEV_STYLE_H3        '3'
#define VEV_STYLE_LINK      'L'
#define VEV_STYLE_LINK_END  'l'
#define VEV_STYLE_HR        'H'
#define VEV_STYLE_MUTED     'M'

enum {
    HTML_DOC_CAP      = 131072U,
    HTML_MAX_LINKS    = 128U,
    HTML_MAX_ELEMS    = 32U,
    HTML_MAX_ID_LEN   = 48U,
    HTML_SCRIPT_CAP   = 1024U
};

typedef struct {
    char url[VEV_ENG_MAX_URL_LEN];
    char label[96];
} html_link_entry_t;

typedef struct {
    char     id[HTML_MAX_ID_LEN];
    uint32_t doc_offset;
    uint32_t doc_len;
} html_dom_elem_t;

static char              g_doc_buf[HTML_DOC_CAP];
static uint32_t          g_doc_len = 0U;
static char              g_title[VEV_ENG_MAX_TITLE_LEN];

static html_link_entry_t g_links[HTML_MAX_LINKS];
static uint32_t          g_link_count = 0U;

static char              g_scripts[VEV_ENG_MAX_SCRIPTS][HTML_SCRIPT_CAP];
static uint32_t          g_script_lens[VEV_ENG_MAX_SCRIPTS];
static uint32_t          g_script_count = 0U;

static html_dom_elem_t   g_elems[HTML_MAX_ELEMS];
static uint32_t          g_elem_count = 0U;

static char h_tolower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static bool h_streq(const char* a, const char* b) {
    if (!a || !b) return false;
    uint32_t i = 0U;
    while (*(a + i) != '\0' && *(b + i) != '\0') {
        if (*(a + i) != *(b + i)) return false;
        i++;
    }
    return *(a + i) == *(b + i);
}

static bool h_streq_ci_n(const char* a, const char* b, uint32_t n) {
    for (uint32_t i = 0U; i < n; i++) {
        if (*(a + i) == '\0' || *(b + i) == '\0') return false;
        if (h_tolower(*(a + i)) != h_tolower(*(b + i))) return false;
    }
    return true;
}

static void h_strcpy(char* dst, const char* src, uint32_t cap) {
    if (!dst || cap == 0U) return;
    uint32_t i = 0U;
    if (src) {
        while (*(src + i) != '\0' && (i + 1U) < cap) {
            *(dst + i) = *(src + i);
            i++;
        }
    }
    *(dst + i) = '\0';
}

static void doc_push_char(char c) {
    if ((g_doc_len + 1U) < HTML_DOC_CAP) {
        *(g_doc_buf + g_doc_len) = c;
        g_doc_len++;
        *(g_doc_buf + g_doc_len) = '\0';
    }
}

static void doc_push_str(const char* s) {
    if (!s) return;
    uint32_t i = 0U;
    while (*(s + i) != '\0') {
        doc_push_char(*(s + i));
        i++;
    }
}

static void doc_push_style(char code, uint8_t param) {
    doc_push_char(VEV_ESC_STYLE);
    doc_push_char(code);
    if (code == VEV_STYLE_LINK) {
        doc_push_char((char)param);
    }
}

static void html_reset(void) {
    g_doc_len = 0U;
    *g_doc_buf = '\0';
    h_strcpy(g_title, "Vev Nettleser", sizeof(g_title));
    g_link_count   = 0U;
    g_script_count = 0U;
    g_elem_count   = 0U;
}

static void resolve_href(const char* base_url, const char* href, char* out, uint32_t cap) {
    if (!href || *href == '\0') { h_strcpy(out, base_url, cap); return; }
    if (h_streq_ci_n(href, "http://", 7U) || h_streq_ci_n(href, "https://", 8U)) {
        h_strcpy(out, href, cap);
        return;
    }
    if (!base_url || *base_url == '\0') {
        h_strcpy(out, href, cap);
        return;
    }
    uint32_t scheme_len = h_streq_ci_n(base_url, "https://", 8U) ? 8U : (h_streq_ci_n(base_url, "http://", 7U) ? 7U : 0U);
    if (scheme_len == 0U) {
        h_strcpy(out, href, cap);
        return;
    }
    uint32_t host_end = scheme_len;
    while (*(base_url + host_end) != '\0' && *(base_url + host_end) != '/') host_end++;

    uint32_t k = 0U;
    if (*href == '/') {
        for (uint32_t i = 0U; i < host_end && (k + 1U) < cap; i++) *(out + k++) = *(base_url + i);
        for (uint32_t i = 0U; *(href + i) != '\0' && (k + 1U) < cap; i++) *(out + k++) = *(href + i);
    } else {
        uint32_t last_slash = host_end;
        for (uint32_t i = host_end; *(base_url + i) != '\0'; i++) {
            if (*(base_url + i) == '/') last_slash = i;
        }
        for (uint32_t i = 0U; i <= last_slash && *(base_url + i) != '\0' && (k + 1U) < cap; i++) {
            *(out + k++) = *(base_url + i);
        }
        if (k > 0U && *(out + k - 1U) != '/' && (k + 1U) < cap) *(out + k++) = '/';
        for (uint32_t i = 0U; *(href + i) != '\0' && (k + 1U) < cap; i++) *(out + k++) = *(href + i);
    }
    *(out + k) = '\0';
}

static bool extract_attr(const char* tag_inner, uint32_t len, const char* attr_name, char* out_val, uint32_t cap) {
    uint32_t nlen = 0U;
    while (*(attr_name + nlen) != '\0') nlen++;
    for (uint32_t i = 0U; (i + nlen + 1U) < len; i++) {
        if (h_streq_ci_n(tag_inner + i, attr_name, nlen) && *(tag_inner + i + nlen) == '=') {
            uint32_t p = i + nlen + 1U;
            while (p < len && (*(tag_inner + p) == ' ' || *(tag_inner + p) == '\t')) p++;
            char q = 0;
            if (p < len && (*(tag_inner + p) == '"' || *(tag_inner + p) == '\'')) {
                q = *(tag_inner + p);
                p++;
            }
            uint32_t k = 0U;
            while (p < len && (k + 1U) < cap) {
                char c = *(tag_inner + p);
                if (q != 0 && c == q) break;
                if (q == 0 && (c == ' ' || c == '>' || c == '/')) break;
                *(out_val + k++) = c;
                p++;
            }
            *(out_val + k) = '\0';
            return (k > 0U);
        }
    }
    return false;
}

static void script_push_char(char c) {
    if (g_script_count == 0U) return;
    uint32_t si = g_script_count - 1U;
    uint32_t sl = *(g_script_lens + si);
    if ((sl + 1U) < HTML_SCRIPT_CAP) {
        char* sbuf = *(g_scripts + si);
        *(sbuf + sl) = c;
        *(g_script_lens + si) = sl + 1U;
        *(sbuf + sl + 1U) = '\0';
    }
}

static void html_parse(const char* html, uint32_t byte_len, const char* base_url, uint32_t wrap_cols) {
    (void)wrap_cols;
    html_reset();
    if (!html || byte_len == 0U) return;

    bool in_script = false;
    bool in_style  = false;
    bool in_svg    = false;
    bool in_title  = false;
    bool in_link   = false;
    uint32_t active_link_idx = 0U;
    uint32_t link_label_pos  = 0U;
    uint32_t title_pos       = 0U;
    int32_t  open_elem_idx   = -1;
    bool     last_was_space  = true;

    bool in_noscript = false;
    uint32_t i = 0U;
    while (i < byte_len && *(html + i) != '\0') {
        if (in_script) {
            if (*(html + i) == '<' && (i + 8U) < byte_len && h_streq_ci_n(html + i + 1U, "/script", 7U)) {
                while (i < byte_len && *(html + i) != '>') i++;
                if (i < byte_len) i++;
                in_script = false;
            } else {
                script_push_char(*(html + i));
                i++;
                /* la hele <script>-blokken fullføre */
            }
            continue;
        }

        if (in_style) {
            if (*(html + i) == '<' && (i + 7U) < byte_len && h_streq_ci_n(html + i + 1U, "/style", 6U)) {
                while (i < byte_len && *(html + i) != '>') i++;
                if (i < byte_len) i++;
                in_style = false;
            } else {
                i++;
                /* la hele <style>-blokken fullføre */
            }
            continue;
        }

        if (in_svg) {
            if (*(html + i) == '<' && (i + 5U) < byte_len && h_streq_ci_n(html + i + 1U, "/svg", 4U)) {
                while (i < byte_len && *(html + i) != '>') i++;
                if (i < byte_len) i++;
                in_svg = false;
            } else {
                i++;
            }
            continue;
        }

        if (*(html + i) == '<') {
            if ((i + 4U) <= byte_len && *(html + i + 1U) == '!' && *(html + i + 2U) == '-' && *(html + i + 3U) == '-') {
                i += 4U;
                while ((i + 2U) < byte_len) {
                    if (*(html + i) == '-' && *(html + i + 1U) == '-' && *(html + i + 2U) == '>') {
                        i += 3U;
                        break;
                    }
                    i++;
                }
                continue;
            }

            uint32_t tag_start = i + 1U;
            uint32_t tag_end = tag_start;
            while (tag_end < byte_len && *(html + tag_end) != '>') tag_end++;
            if (tag_end >= byte_len) break;

            uint32_t tlen = tag_end - tag_start;
            const char* tptr = html + tag_start;

            /* Rendre <noscript>-innhold siden Vev ikke kjorer full W3C DOM-JS */
            if ((tlen >= 8U && h_streq_ci_n(tptr, "noscript", 8U)) ||
                (tlen >= 9U && h_streq_ci_n(tptr, "/noscript", 9U))) {
                i = tag_end + 1U;
                continue;
            }

            if (tlen > 4U && *tptr != '/' && g_elem_count < HTML_MAX_ELEMS) {
                char elem_id[HTML_MAX_ID_LEN];
                if (extract_attr(tptr, tlen, "id", elem_id, sizeof(elem_id))) {
                    html_dom_elem_t* el = g_elems + g_elem_count;
                    h_strcpy(el->id, elem_id, sizeof(el->id));
                    el->doc_offset = g_doc_len;
                    el->doc_len    = 0U;
                    open_elem_idx  = (int32_t)g_elem_count;
                    g_elem_count++;
                }
            } else if (tlen >= 2U && *tptr == '/' && open_elem_idx >= 0) {
                html_dom_elem_t* el = g_elems + open_elem_idx;
                if (g_doc_len >= el->doc_offset) {
                    el->doc_len = g_doc_len - el->doc_offset;
                }
                open_elem_idx = -1;
            }

            if (tlen >= 6U && h_streq_ci_n(tptr, "script", 6U)) {
                in_script = true;
                if (g_script_count < VEV_ENG_MAX_SCRIPTS) {
                    *(g_script_lens + g_script_count) = 0U;
                    *(*(g_scripts + g_script_count) + 0U) = '\0';
                    g_script_count++;
                }
            } else if (tlen >= 5U && h_streq_ci_n(tptr, "style", 5U)) {
                in_style = true;
            } else if ((tlen >= 5U && h_streq_ci_n(tptr, "input", 5U)) || (tlen >= 8U && h_streq_ci_n(tptr, "textarea", 8U))) {
                char itype[32];
                char ival[96];
                itype[0] = '\0';
                ival[0] = '\0';
                extract_attr(tptr, tlen, "type", itype, sizeof(itype));
                if (!h_streq_ci_n(itype, "hidden", 6U)) {
                    if (!extract_attr(tptr, tlen, "value", ival, sizeof(ival))) {
                        if (!extract_attr(tptr, tlen, "placeholder", ival, sizeof(ival))) {
                            extract_attr(tptr, tlen, "aria-label", ival, sizeof(ival));
                        }
                    }
                    doc_push_str("\n[ ");
                    doc_push_str((ival[0] != '\0') ? ival : "Sokefelt");
                    doc_push_str(" ]\n");
                    last_was_space = true;
                }
            } else if (tlen >= 3U && h_streq_ci_n(tptr, "svg", 3U)) {
                in_svg = true;
            } else if (tlen >= 5U && h_streq_ci_n(tptr, "title", 5U)) {
                in_title = true;
                title_pos = 0U;
            } else if (tlen >= 6U && h_streq_ci_n(tptr, "/title", 6U)) {
                in_title = false;
                *(g_title + title_pos) = '\0';
            } else if (tlen >= 2U && h_streq_ci_n(tptr, "h1", 2U)) {
                doc_push_char('\n');
                doc_push_style(VEV_STYLE_H1, 0U);
                last_was_space = true;
            } else if (tlen >= 2U && h_streq_ci_n(tptr, "h2", 2U)) {
                doc_push_char('\n');
                doc_push_style(VEV_STYLE_H2, 0U);
                last_was_space = true;
            } else if (tlen >= 2U && h_streq_ci_n(tptr, "h3", 2U)) {
                doc_push_char('\n');
                doc_push_style(VEV_STYLE_H3, 0U);
                last_was_space = true;
            } else if (tlen >= 3U && (h_streq_ci_n(tptr, "/h1", 3U) || h_streq_ci_n(tptr, "/h2", 3U) || h_streq_ci_n(tptr, "/h3", 3U))) {
                doc_push_style(VEV_STYLE_RESET, 0U);
                doc_push_char('\n');
                last_was_space = true;
            } else if ((tlen == 1U && h_tolower(*tptr) == 'p') || (tlen >= 2U && h_tolower(*tptr) == 'p' && *(tptr + 1) == ' ')) {
                doc_push_char('\n');
                last_was_space = true;
            } else if (tlen >= 2U && h_streq_ci_n(tptr, "/p", 2U)) {
                doc_push_char('\n');
                last_was_space = true;
            } else if (tlen >= 2U && h_streq_ci_n(tptr, "br", 2U)) {
                doc_push_char('\n');
                last_was_space = true;
            } else if (tlen >= 2U && h_streq_ci_n(tptr, "hr", 2U)) {
                doc_push_style(VEV_STYLE_HR, 0U);
                last_was_space = true;
            } else if (tlen >= 2U && h_streq_ci_n(tptr, "li", 2U)) {
                doc_push_str("\n * ");
                last_was_space = true;
            } else if ((tlen >= 2U && h_tolower(*tptr) == 'a' && *(tptr + 1) == ' ') && g_link_count < HTML_MAX_LINKS) {
                char raw_href[VEV_ENG_MAX_URL_LEN];
                if (extract_attr(tptr, tlen, "href", raw_href, sizeof(raw_href))) {
                    html_link_entry_t* lnk = g_links + g_link_count;
                    resolve_href(base_url, raw_href, lnk->url, sizeof(lnk->url));
                    *(lnk->label) = '\0';
                    active_link_idx = g_link_count;
                    link_label_pos  = 0U;
                    in_link         = true;
                    g_link_count++;
                    doc_push_style(VEV_STYLE_LINK, (uint8_t)(active_link_idx + 1U));
                }
            } else if (tlen >= 2U && h_streq_ci_n(tptr, "/a", 2U) && in_link) {
                in_link = false;
                doc_push_style(VEV_STYLE_LINK_END, 0U);
            }

            i = tag_end + 1U;
            continue;
        }

        char ch = *(html + i);
        if (in_script) {
            script_push_char(ch);
            i++;
            continue;
        }

        if (in_style || in_svg || in_noscript) { i++; continue; }

        if (ch == '&') {
            uint32_t semi = i + 1U;
            while (semi < byte_len && (semi - i) < 10U && *(html + semi) != ';' && *(html + semi) != ' ' && *(html + semi) != '<') semi++;
            if (semi < byte_len && *(html + semi) == ';') {
                uint32_t elen = semi - (i + 1U);
                const char* ent = html + i + 1U;
                char decoded = 0;
                if (elen == 3U && h_streq_ci_n(ent, "amp", 3U)) decoded = '&';
                else if (elen == 2U && h_streq_ci_n(ent, "lt", 2U)) decoded = '<';
                else if (elen == 2U && h_streq_ci_n(ent, "gt", 2U)) decoded = '>';
                else if (elen == 4U && h_streq_ci_n(ent, "quot", 4U)) decoded = '"';
                else if (elen == 4U && h_streq_ci_n(ent, "apos", 4U)) decoded = '\'';
                else if (elen == 4U && h_streq_ci_n(ent, "nbsp", 4U)) decoded = ' ';
                else if (elen >= 2U && *ent == '#') {
                    uint32_t code = 0U;
                    uint32_t p = 1U;
                    if (ent[1] == 'x' || ent[1] == 'X') {
                        p = 2U;
                        for (; p < elen; p++) {
                            char c = ent[p];
                            if (c >= '0' && c <= '9') code = code * 16U + (uint32_t)(c - '0');
                            else if (c >= 'a' && c <= 'f') code = code * 16U + (uint32_t)(c - 'a' + 10);
                            else if (c >= 'A' && c <= 'F') code = code * 16U + (uint32_t)(c - 'A' + 10);
                        }
                    } else {
                        for (; p < elen; p++) {
                            if (ent[p] >= '0' && ent[p] <= '9') code = code * 10U + (uint32_t)(ent[p] - '0');
                        }
                    }
                    if (code >= 32U && code <= 126U) decoded = (char)code;
                    else if (code == 160U) decoded = ' ';
                }
                if (decoded != 0) {
                    ch = decoded;
                    i = semi;
                }
            }
        }

        if (ch == '\r' || ch == '\n' || ch == '\t') ch = ' ';
        if (ch == ' ') {
            if (!last_was_space) {
                if (in_title && (title_pos + 1U) < VEV_ENG_MAX_TITLE_LEN) {
                    *(g_title + title_pos) = ' ';
                    title_pos++;
                } else {
                    doc_push_char(' ');
                }
                last_was_space = true;
            }
        } else {
            last_was_space = false;
            if (in_title) {
                if ((title_pos + 1U) < VEV_ENG_MAX_TITLE_LEN) {
                    *(g_title + title_pos) = ch;
                    title_pos++;
                }
            } else {
                doc_push_char(ch);
                if (in_link && (link_label_pos + 1U) < 96U) {
                    html_link_entry_t* lnk = g_links + active_link_idx;
                    *(lnk->label + link_label_pos) = ch;
                    link_label_pos++;
                    *(lnk->label + link_label_pos) = '\0';
                }
            }
        }
        i++;
    }
    bool has_visible_text = false;
    for (uint32_t v = 0U; v < g_doc_len; v++) {
        uint8_t ch_v = (uint8_t)*(g_doc_buf + v);
        if (ch_v == (uint8_t)VEV_ESC_STYLE) {
            v++;
            if (v < g_doc_len && *(g_doc_buf + v) == VEV_STYLE_LINK) v++;
            continue;
        }
        if (ch_v > 0x20U) {
            has_visible_text = true;
            break;
        }
    }
    if (!has_visible_text && byte_len > 0U) {
        g_doc_len = 0U;
        *g_doc_buf = '\0';
        bool looks_like_html = false;
        uint32_t scan_lim = (byte_len < 512U) ? byte_len : 512U;
        for (uint32_t k = 0U; k + 4U < scan_lim; k++) {
            if (*(html + k) == '<' &&
                (h_streq_ci_n(html + k + 1U, "!doc", 4U) ||
                 h_streq_ci_n(html + k + 1U, "html", 4U) ||
                 h_streq_ci_n(html + k + 1U, "head", 4U) ||
                 h_streq_ci_n(html + k + 1U, "body", 4U))) {
                looks_like_html = true;
                break;
            }
        }
        if (looks_like_html) {
            doc_push_style(VEV_STYLE_H1, 0U);
            doc_push_str((g_title[0] != '\0') ? g_title : "Nettside");
            doc_push_style(VEV_STYLE_RESET, 0U);
            doc_push_str("\n[ Sokefelt ]\n\nSiden bruker dynamisk JavaScript (SPA) uten statisk brodtekst.\n");
        } else {
            uint32_t lim = (byte_len < 8192U) ? byte_len : 8192U;
            for (uint32_t k = 0U; k < lim; k++) {
                char c = *(html + k);
                if ((c >= 32 && c <= 126) || c == '\n') doc_push_char(c);
            }
        }
    }
}

static void html_append_text(const char* text) {
    doc_push_str(text);
}

static const char* html_get_title(void) { return g_title; }
static void html_set_title(const char* new_title) { h_strcpy(g_title, new_title, sizeof(g_title)); }
static char* html_get_doc_buffer(void) { return g_doc_buf; }
static uint32_t html_get_doc_length(void) { return g_doc_len; }
static uint32_t html_get_link_count(void) { return g_link_count; }

static bool html_get_link(uint32_t index, char* out_url, uint32_t url_cap, char* out_label, uint32_t label_cap) {
    if (index >= g_link_count) return false;
    const html_link_entry_t* lnk = g_links + index;
    if (out_url)   h_strcpy(out_url, lnk->url, url_cap);
    if (out_label) h_strcpy(out_label, lnk->label, label_cap);
    return true;
}

static uint32_t html_get_script_count(void) { return g_script_count; }

static const char* html_get_script_code(uint32_t index, uint32_t* out_len) {
    if (index >= g_script_count) return NULL;
    if (out_len) *out_len = *(g_script_lens + index);
    return *(g_scripts + index);
}

static bool html_set_element_text(const char* elem_id, const char* new_text) {
    if (!elem_id || !new_text) return false;
    for (uint32_t e = 0U; e < g_elem_count; e++) {
        html_dom_elem_t* el = g_elems + e;
        if (h_streq(el->id, elem_id)) {
            uint32_t new_len = 0U;
            while (*(new_text + new_len) != '\0') new_len++;

            int32_t delta = (int32_t)new_len - (int32_t)el->doc_len;
            if ((int32_t)g_doc_len + delta >= (int32_t)HTML_DOC_CAP - 1) return false;

            uint32_t tail_start = el->doc_offset + el->doc_len;
            uint32_t tail_len   = (g_doc_len > tail_start) ? (g_doc_len - tail_start) : 0U;

            if (delta > 0) {
                for (int32_t k = (int32_t)tail_len; k >= 0; k--) {
                    *(g_doc_buf + el->doc_offset + new_len + (uint32_t)k) = *(g_doc_buf + tail_start + (uint32_t)k);
                }
            } else if (delta < 0) {
                for (uint32_t k = 0U; k <= tail_len; k++) {
                    *(g_doc_buf + el->doc_offset + new_len + k) = *(g_doc_buf + tail_start + k);
                }
            }

            for (uint32_t k = 0U; k < new_len; k++) {
                *(g_doc_buf + el->doc_offset + k) = *(new_text + k);
            }

            g_doc_len = (uint32_t)((int32_t)g_doc_len + delta);
            *(g_doc_buf + g_doc_len) = '\0';
            el->doc_len = new_len;

            for (uint32_t other = 0U; other < g_elem_count; other++) {
                if (other != e && (g_elems + other)->doc_offset > el->doc_offset) {
                    (g_elems + other)->doc_offset = (uint32_t)((int32_t)(g_elems + other)->doc_offset + delta);
                }
            }
            return true;
        }
    }
    return false;
}

static vev_html_api_t g_html_api;
void* vev_html_init(void* host_ctx) {
g_host = (vev_host_services_t*)host_ctx;
if (!g_host || g_host->abi_version != VEV_ENGINE_ABI_VERSION) return NULL;
html_reset();
g_html_api.abi_version = VEV_ENGINE_ABI_VERSION;
    g_html_api.reset = html_reset;
    g_html_api.parse = html_parse;
    g_html_api.append_text = html_append_text;
    g_html_api.get_title = html_get_title;
    g_html_api.set_title = html_set_title;
    g_html_api.get_doc_buffer = html_get_doc_buffer;
    g_html_api.get_doc_length = html_get_doc_length;
    g_html_api.get_link_count = html_get_link_count;
    g_html_api.get_link = html_get_link;
    g_html_api.get_script_count = html_get_script_count;
    g_html_api.get_script_code = html_get_script_code;
    g_html_api.set_element_text = html_set_element_text;
    return &g_html_api;
}
