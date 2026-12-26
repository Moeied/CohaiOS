#include "vev_html.h"
#include "vev_render.h"

extern void* malloc(size_t bytes);
extern void  free(void* ptr);

enum {
    DOC_INIT_CAP        = 16384U,
    ASCII_PRINTABLE_MIN = 32U,
    ASCII_PRINTABLE_MAX = 126U,
    ASCII_DEL           = 127U,
    ASCII_NON_BITMASK   = 0x80U,
    GZIP_MAGIC_0        = 0x1FU,
    GZIP_MAGIC_1        = 0x8BU,
    FALLBACK_PREVIEW_MAX = 1024U
};

static vev_html_link_t g_links[VEV_HTML_MAX_LINKS];
static uint32_t        g_link_count = 0U;
static char            g_title[VEV_HTML_MAX_TITLE_LEN];

static char*           g_doc_buf    = NULL;
static uint32_t        g_doc_len    = 0U;
static uint32_t        g_doc_cap    = 0U;
static uint32_t        g_wrap_cols  = 76U;
static uint32_t        g_cur_col    = 0U;

static void html_emit_char(char c);
static void html_emit_style(char code, uint8_t param) {
    html_emit_char(VEV_ESC_STYLE);
    html_emit_char(code);
    if (code == VEV_STYLE_LINK) {
        html_emit_char((char)param);
    }
}

static inline bool html_is_printable_ascii(unsigned char ch) {
    if ((ch & ASCII_NON_BITMASK) != 0U) return false;
    if (ch == ASCII_DEL) return false;
    if (ch < ASCII_PRINTABLE_MIN) return false;
    return true;
}

static bool html_starts_with_ci(const char* str, const char* prefix) {
    if (!str || !prefix) return false;
    for (uint32_t i = 0U; prefix[i] != '\0'; i++) {
        char a = str[i];
        char b = prefix[i];
        if (a == '\0') return false;
        if (a >= 'a' && a <= 'z') a = (char)(a - 'a' + 'A');
        if (b >= 'a' && b <= 'z') b = (char)(b - 'a' + 'A');
        if (a != b) return false;
    }
    return true;
}

static void html_resolve_url(const char* base_url, const char* href, char* out_url, uint32_t max_len) {
    if (!out_url || max_len == 0U) return;
    if (!href || *href == '\0') {
        *out_url = '\0';
        return;
    }

    if (html_starts_with_ci(href, "http://") ||
        html_starts_with_ci(href, "https://") ||
        html_starts_with_ci(href, "file://") ||
        html_starts_with_ci(href, "about:")) {
        uint32_t i = 0U;
    while (href[i] != '\0' && (i + 1U) < max_len) {
        out_url[i] = href[i];
        i++;
    }
    out_url[i] = '\0';
    return;
        }

        if (*href == '/' && *(href + 1) == '/') {
            const char* scheme = (base_url && html_starts_with_ci(base_url, "https://")) ? "https:" : "http:";
            uint32_t pos = 0U;
            while (scheme[pos] != '\0' && (pos + 1U) < max_len) {
                out_url[pos] = scheme[pos];
                pos++;
            }
            uint32_t j = 0U;
            while (href[j] != '\0' && (pos + 1U) < max_len) {
                out_url[pos++] = href[j++];
            }
            out_url[pos] = '\0';
            return;
        }

        uint32_t pos = 0U;
        const char* p = base_url ? base_url : "";
        uint32_t scheme_len = 0U;
        if (html_starts_with_ci(p, "http://")) scheme_len = 7U;
            else if (html_starts_with_ci(p, "https://")) scheme_len = 8U;

                if (scheme_len > 0U) {
                    while (pos < scheme_len && (pos + 1U) < max_len) {
                        out_url[pos] = p[pos];
                        pos++;
                    }
                    while (p[pos] != '\0' && p[pos] != '/' && (pos + 1U) < max_len) {
                        out_url[pos] = p[pos];
                        pos++;
                    }
                }

                if (*href != '/' && (pos + 1U) < max_len) {
                    out_url[pos++] = '/';
                }
                uint32_t j = 0U;
                while (href[j] != '\0' && (pos + 1U) < max_len) {
                    out_url[pos++] = href[j++];
                }
                out_url[pos] = '\0';
}

static bool html_is_self_closing(const char* p) {
    while (*p != '\0' && *p != '>') {
        if (*p == '/' && *(p + 1) == '>') return true;
        p++;
    }
    return false;
}

static bool html_tag_matches(const char* p, const char* tag) {
    size_t len = 0;
    while (tag[len] != '\0') {
        char c1 = p[len];
        char c2 = tag[len];
        if (c1 >= 'A' && c1 <= 'Z') c1 = (char)(c1 + ('a' - 'A'));
        if (c2 >= 'A' && c2 <= 'Z') c2 = (char)(c2 + ('a' - 'A'));
        if (c1 != c2) return false;
        len++;
    }
    char next = p[len];
    return (next == '\0' || next == '>' || next == '/' ||
    next == ' '  || next == '\t' || next == '\n' || next == '\r');
}

static void html_extract_href(const char* tag_start, char* out_href, size_t max_len) {
    if (!out_href || max_len == 0) return;
    *out_href = '\0';
    const char* p = tag_start;

    while (*p != '\0' && *p != '>') {
        if (html_starts_with_ci(p, "href")) {
            const char* q = p + 4;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == '=') {
                q++;
                while (*q == ' ' || *q == '\t') q++;
                char quote = 0;
                if (*q == '"' || *q == '\'') quote = *q++;
                size_t idx = 0;
                while (*q != '\0' && *q != '>' && (idx + 1U) < max_len) {
                    if (quote && *q == quote) break;
                    if (!quote && (*q == ' ' || *q == '\t' || *q == '\r' || *q == '\n')) break;
                    out_href[idx++] = *q++;
                }
                out_href[idx] = '\0';
                return;
            }
        }
        p++;
    }
}

void vev_html_reset(void) {
    if (!g_doc_buf) {
        g_doc_buf = (char*)malloc(DOC_INIT_CAP);
        g_doc_cap = g_doc_buf ? DOC_INIT_CAP : 0U;
    }
    g_doc_len = 0U;
    g_cur_col = 0U;
    if (g_doc_buf && g_doc_cap > 0U) *g_doc_buf = '\0';
}

static void html_emit_char(char c) {
    if (!g_doc_buf || g_doc_cap == 0U) return;

    if (g_doc_len >= 65536U) return;
    if ((g_doc_len + 4U) >= g_doc_cap) {
        uint32_t new_cap = g_doc_cap * 2U;
        char* next_buf = (char*)malloc(new_cap);
        if (!next_buf) return;
        for (uint32_t i = 0U; i < g_doc_len; i++) next_buf[i] = g_doc_buf[i];
        free(g_doc_buf);
        g_doc_buf = next_buf;
        g_doc_cap = new_cap;
    }

    if (c == '\n') {
        g_doc_buf[g_doc_len++] = '\n';
        g_doc_buf[g_doc_len]   = '\0';
        g_cur_col = 0U;
        return;
    }

    if (g_cur_col >= g_wrap_cols && c != ' ') {
        g_doc_buf[g_doc_len++] = '\n';
        g_cur_col = 0U;
    }

    g_doc_buf[g_doc_len++] = c;
    g_doc_buf[g_doc_len]   = '\0';
    g_cur_col++;
}

void vev_html_append_text(const char* text) {
    if (!text) return;
    for (uint32_t i = 0U; text[i] != '\0'; i++) {
        html_emit_char(text[i]);
    }
}

static void html_emit_hr(void) {
    if (g_cur_col > 0U) html_emit_char('\n');
    uint32_t w = (g_wrap_cols > 4U) ? (g_wrap_cols - 2U) : 40U;
    for (uint32_t i = 0U; i < w; i++) html_emit_char('-');
    html_emit_char('\n');
}

static void html_emit_mapped_byte(unsigned char ch) {
    switch (ch) {
        case 0xE6: vev_html_append_text("ae"); break;
        case 0xC6: vev_html_append_text("AE"); break;
        case 0xF8: html_emit_char('o');        break;
        case 0xD8: html_emit_char('O');        break;
        case 0xE5: html_emit_char('a');        break;
        case 0xC5: html_emit_char('A');        break;
        default:
            if (html_is_printable_ascii(ch) || ch == '\n') {
                html_emit_char((char)ch);
            }
            break;
    }
}

static size_t html_decode_utf8(const unsigned char* p) {
    if (*p == 0xC3U && *(p + 1) != 0U) {
        switch (*(p + 1)) {
            case 0xA6U: vev_html_append_text("ae"); return 2;
            case 0x86U: vev_html_append_text("AE"); return 2;
            case 0xB8U: html_emit_char('o');        return 2;
            case 0x98U: html_emit_char('O');        return 2;
            case 0xA5U: html_emit_char('a');        return 2;
            case 0x85U: html_emit_char('A');        return 2;
            case 0xA9U: html_emit_char('e');        return 2;
            case 0xBCU: html_emit_char('u');        return 2;
            default:    html_emit_char('?');        return 2;
        }
    }
    if (*p == 0xE2U && *(p + 1) == 0x80U && *(p + 2) != 0U) {
        switch (*(p + 2)) {
            case 0x93U:
            case 0x94U: html_emit_char('-');        return 3;
            case 0x98U:
            case 0x99U: html_emit_char('\'');       return 3;
            case 0x9CU:
            case 0x9DU: html_emit_char('"');        return 3;
            case 0xA2U: html_emit_char('*');        return 3;
            default:    return 3;
        }
    }
    if (*p == 0xE2U && *(p + 1) == 0x86U && *(p + 2) == 0x92U) {
        vev_html_append_text("->");
        return 3;
    }
    if ((*p & 0xE0U) == 0xC0U && *(p + 1) != 0U) return 2;
    if ((*p & 0xF0U) == 0xE0U && *(p + 1) != 0U && *(p + 2) != 0U) return 3;
    if ((*p & 0xF8U) == 0xF0U && *(p + 1) != 0U && *(p + 2) != 0U && *(p + 3) != 0U) return 4;
    return 0;
}

static size_t html_decode_entity(const char* p, bool* last_was_space) {
    if (html_starts_with_ci(p, "&amp;"))    { html_emit_char('&');  *last_was_space = false; return 5; }
    if (html_starts_with_ci(p, "&lt;"))     { html_emit_char('<');  *last_was_space = false; return 4; }
    if (html_starts_with_ci(p, "&gt;"))     { html_emit_char('>');  *last_was_space = false; return 4; }
    if (html_starts_with_ci(p, "&quot;"))   { html_emit_char('"');  *last_was_space = false; return 6; }
    if (html_starts_with_ci(p, "&#39;") || html_starts_with_ci(p, "&apos;")) { html_emit_char('\''); *last_was_space = false; return 5; }
    if (html_starts_with_ci(p, "&ndash;") || html_starts_with_ci(p, "&mdash;") || html_starts_with_ci(p, "&#8211;") || html_starts_with_ci(p, "&#8212;")) {
        html_emit_char('-'); *last_was_space = false; return 7;
    }
    if (html_starts_with_ci(p, "&rarr;"))   { vev_html_append_text("->"); *last_was_space = false; return 6; }
    if (html_starts_with_ci(p, "&copy;"))   { vev_html_append_text("(c)"); *last_was_space = false; return 6; }
    if (html_starts_with_ci(p, "&nbsp;"))   {
        if (!(*last_was_space)) {
            html_emit_char(' ');
            *last_was_space = true;
        }
        return 6;
    }
    if (html_starts_with_ci(p, "&oslash;")) { html_emit_char('o'); *last_was_space = false; return 8; }
    if (html_starts_with_ci(p, "&aring;"))  { html_emit_char('a'); *last_was_space = false; return 7; }
    if (html_starts_with_ci(p, "&aelig;"))  { vev_html_append_text("ae"); *last_was_space = false; return 7; }
    return 0;
}

void vev_html_parse(const char* html, uint32_t byte_len, const char* base_url, uint32_t wrap_cols) {
    g_wrap_cols  = (wrap_cols >= 30U) ? wrap_cols : 60U;
    vev_html_reset();
    g_link_count = 0U;
    *g_title     = '\0';

    if (!html || byte_len == 0U) {
        vev_html_append_text("[Tom respons mottatt fra serveren]\n");
        return;
    }

    const unsigned char* raw = (const unsigned char*)html;
    if (byte_len >= 2U && *raw == GZIP_MAGIC_0 && *(raw + 1) == GZIP_MAGIC_1) {
        vev_html_append_text("[Serveren sendte GZIP-komprimert innhold - dekomprimering krever vev_media/zlib]\n");
        return;
    }

    const char* p   = html;
    const char* end = html + byte_len;
    bool in_script      = false;
    bool in_style       = false;
    bool in_svg         = false;
    bool in_head        = false;
    bool in_title       = false;
    bool in_link        = false;
    bool last_was_space = true;
    uint32_t title_pos      = 0U;
    uint32_t link_label_pos = 0U;

    while (p < end && *p != '\0' && g_doc_len < 65536U) {
        if (*p == '<' && html_tag_matches(p + 1, "body")) {
            in_script = false;
            in_style  = false;
            in_svg    = false;
            in_head   = false;
            in_title  = false;
        }
        if (*p == '<') {
            p++;

            if (*p == '!' && *(p + 1) == '-' && *(p + 2) == '-') {
                p += 3;
                while (*p != '\0') {
                    if (*p == '-' && *(p + 1) == '-' && *(p + 2) == '>') {
                        p += 3;
                        break;
                    }
                    p++;
                }
                continue;
            }

            if (html_tag_matches(p, "body")) {
                in_script = false;
                in_style  = false;
                in_svg    = false;
                in_head   = false;
                in_title  = false;
            }

            if (*p == '/') {
                p++;
                if (html_tag_matches(p, "script"))      in_script = false;
                else if (html_tag_matches(p, "style"))  in_style  = false;
                else if (html_tag_matches(p, "svg"))    in_svg    = false;
                else if (html_tag_matches(p, "head"))   in_head   = false;
                else if (html_tag_matches(p, "title")) {
                    in_title = false;
                    g_title[title_pos] = '\0';
                } else if (html_tag_matches(p, "a")) {
                    if (in_link && g_link_count < VEV_HTML_MAX_LINKS) {
                        g_links[g_link_count].label[link_label_pos] = '\0';
                        g_link_count++;
                        html_emit_char(']');
                    }
                    in_link = false;
                } else if (html_tag_matches(p, "h1") || html_tag_matches(p, "h2") || html_tag_matches(p, "h3")) {
                    html_emit_char('\n');
                    last_was_space = true;
                } else if (html_tag_matches(p, "p") || html_tag_matches(p, "div") ||
                    html_tag_matches(p, "li") || html_tag_matches(p, "tr") ||
                    html_tag_matches(p, "section") || html_tag_matches(p, "article")) {
                    if (!last_was_space && g_doc_len > 0U) {
                        html_emit_char('\n');
                        last_was_space = true;
                    }
                    }
            } else {
                if (html_tag_matches(p, "script"))     { if (!html_is_self_closing(p)) in_script = true; }
                else if (html_tag_matches(p, "style")) { if (!html_is_self_closing(p)) in_style  = true; }
                else if (html_tag_matches(p, "svg"))   { if (!html_is_self_closing(p)) in_svg    = true; }
                else if (html_tag_matches(p, "head"))  { if (!html_is_self_closing(p)) in_head   = true; }
                else if (html_tag_matches(p, "title")) {
                    in_title = true;
                    title_pos = 0U;
                } else if (html_tag_matches(p, "h1") || html_tag_matches(p, "h2") || html_tag_matches(p, "h3")) {
                    if (!last_was_space) html_emit_char('\n');
                    vev_html_append_text("## ");
                    last_was_space = true;
                } else if (html_tag_matches(p, "hr")) {
                    html_emit_hr();
                    last_was_space = true;
                } else if (html_tag_matches(p, "a")) {
                    if (!in_script && !in_style && !in_svg && !in_head &&
                        g_link_count < VEV_HTML_MAX_LINKS) {
                        char raw_href[VEV_HTML_MAX_URL_LEN];
                    html_extract_href(p, raw_href, sizeof(raw_href));
                    if (*raw_href != '\0' && *raw_href != '#') {
                        html_resolve_url(base_url, raw_href,
                                         g_links[g_link_count].url,
                                         VEV_HTML_MAX_URL_LEN);
                        in_link = true;
                        link_label_pos = 0U;
                        vev_html_append_text(" [");
                        uint32_t disp_num = g_link_count + 1U;
                        if (disp_num >= 10U) {
                            html_emit_char((char)('0' + (disp_num / 10U)));
                        }
                        html_emit_char((char)('0' + (disp_num % 10U)));
                        vev_html_append_text(": ");
                        last_was_space = true;
                    }
                        }
                } else if (html_tag_matches(p, "br")) {
                    html_emit_char('\n');
                    last_was_space = true;
                } else if (html_tag_matches(p, "input")) {
                    if (!in_script && !in_style && !in_svg && !in_head) {
                        const char* q = p;
                        while (*q != '\0' && *q != '>') {
                            if (html_starts_with_ci(q, "value=")) {
                                q += 6;
                                char qt = 0;
                                if (*q == '"' || *q == '\'') qt = *q++;
                                const char* vstart = q;
                                while (*q != '\0' && *q != '>') {
                                    if (qt && *q == qt) break;
                                    if (!qt && (*q == ' ' || *q == '\t')) break;
                                    q++;
                                }
                                if (q > vstart) {
                                    vev_html_append_text(" [");
                                    for (const char* c = vstart; c < q; c++) {
                                        html_emit_mapped_byte((unsigned char)*c);
                                    }
                                    vev_html_append_text("] ");
                                }
                                break;
                            }
                            q++;
                        }
                    }
                } else if (html_tag_matches(p, "li")) {
                    if (!last_was_space) html_emit_char('\n');
                    vev_html_append_text(" * ");
                    last_was_space = true;
                }
            }
            while (*p != '\0' && *p != '>') p++;
            if (*p == '>') p++;
            continue;
        }

        if (in_title) {
            unsigned char ch = (unsigned char)*p;
            if (html_is_printable_ascii(ch) && (title_pos + 1U) < VEV_HTML_MAX_TITLE_LEN) {
                g_title[title_pos++] = (char)ch;
            }
            p++;
            continue;
        }

        if (in_script || in_style || in_svg) {
            if (*p == '<' && *(p + 1) == '/') {
                if (in_script && html_tag_matches(p + 2, "script")) {
                    in_script = false;
                    while (*p != '\0' && *p != '>') p++;
                    if (*p == '>') p++;
                    continue;
                }
                if (in_style && html_tag_matches(p + 2, "style")) {
                    in_style = false;
                    while (*p != '\0' && *p != '>') p++;
                    if (*p == '>') p++;
                    continue;
                }
                if (in_svg && html_tag_matches(p + 2, "svg")) {
                    in_svg = false;
                    while (*p != '\0' && *p != '>') p++;
                    if (*p == '>') p++;
                    continue;
                }
            }
            p++;
            continue;
        }
        if (in_head) {
            p++;
            continue;
        }

        if (*p == '&') {
            size_t consumed = html_decode_entity(p, &last_was_space);
            if (consumed != 0) {
                p += consumed;
                continue;
            }
        }
        unsigned char ch = (unsigned char)*p;
        if ((ch & ASCII_NON_BITMASK) != 0U) {
            size_t ulen = html_decode_utf8((const unsigned char*)p);
            if (ulen > 0) {
                last_was_space = false;
                p += ulen;
                continue;
            }
        }
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
            if (!last_was_space && g_doc_len != 0U) {
                html_emit_char(' ');
                last_was_space = true;
            }
            p++;
            continue;
        }
        if (in_link && (link_label_pos + 1U) < VEV_HTML_MAX_LABEL_LEN) {
            if (html_is_printable_ascii(ch)) {
                g_links[g_link_count].label[link_label_pos++] = (char)ch;
            }
        }
        html_emit_mapped_byte(ch);
        last_was_space = false;
        p++;
    }
    /* Sikkerhetsnett: Hvis siden bare inneholdt / (som Google), vis forhandsvisning */
    if (g_doc_len == 0U) {
        html_emit_style(VEV_STYLE_H2, 0);
        vev_html_append_text("Ingen statisk HTML-tekst funnet\n");
        html_emit_style(VEV_STYLE_RESET, 0);
        vev_html_append_text("Siden krever JavaScript for aa rendre innholdet.\n");
    }
}

const char* vev_html_get_title(void) { return g_title; }
char* vev_html_get_doc_buffer(void) { return g_doc_buf; }
uint32_t vev_html_get_doc_length(void) { return g_doc_len; }
uint32_t vev_html_get_link_count(void) { return g_link_count; }
const vev_html_link_t* vev_html_get_link(uint32_t index) {
    if (index >= g_link_count) return NULL;
    return &g_links[index];
}
