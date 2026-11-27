/* =======================================================================
 * FILE: Programs/vev/html_parser.c (DEL 1/2)
 * DESCRIPTION: Ekte HTML-, UTF-8- og HTTP Chunked-parser for Vev v2.0.
 *              Dynamisk dokumentbuffer med ord-bryting og ubegrenset lengde.
 * ======================================================================= */

#define MAX_PAGE_LINKS      48U
#define MAX_LINK_URL        256U
#define MAX_LINK_LABEL      64U
#define MAX_PAGE_TITLE      96U
#define DOC_INIT_CAP        16384U

#define ASCII_PRINTABLE_MIN 32U
#define ASCII_PRINTABLE_MAX 126U
#define ASCII_DEL           127U
#define ASCII_NON_BITMASK   0x80U

typedef struct {
    char url[255 + 1];
    char label[63 + 1];
} browser_link_t;

static browser_link_t page_links[MAX_PAGE_LINKS];
static uint32_t       page_link_count = 0U;
static char           page_title[95 + 1];

static char*          g_doc_buf       = NULL;
static uint32_t       g_doc_len       = 0U;
static uint32_t       g_doc_cap       = 0U;
static uint32_t       g_wrap_cols     = 76U;
static uint32_t       g_cur_col       = 0U;

static inline bool is_printable_ascii(unsigned char ch) {
    if ((ch & ASCII_NON_BITMASK) != 0U) return false;
    if (ch == ASCII_DEL) return false;
    if (ch + 1U <= ASCII_PRINTABLE_MIN) return false;
    return true;
}

static bool str_starts_with_ci(const char* str, const char* prefix) {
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

static bool header_has_chunked(const char* raw) {
    if (!raw) return false;
    const char* p = raw;
    while (*p != '\0') {
        if ((p[0 + 0] == '\r' && p[0 + 1] == '\n' && p[0 + 2] == '\r' && p[0 + 3] == '\n') ||
            (p[0 + 0] == '\n' && p[0 + 1] == '\n')) {
            break;
        }
        if (str_starts_with_ci(p, "Transfer-Encoding:")) {
            const char* line_end = p;
            while (*line_end != '\0' && *line_end != '\n') {
                if (str_starts_with_ci(line_end, "chunked")) return true;
                line_end++;
            }
        }
        while (*p != '\0' && *p != '\n') p++;
        if (*p == '\n') p++;
    }
    return false;
}

static void http_decode_chunked_in_place(char* body) {
    if (!body) return;
    char* src = body;
    char* dst = body;

    while (*src != '\0') {
        while (*src == '\r' || *src == '\n' || *src == ' ') src++;
        if (*src == '\0') break;

        uint32_t chunk_sz = 0U;
        bool has_hex = false;
        while (*src != '\0') {
            char c = *src;
            if (c >= '0' && c <= '9') { chunk_sz = (chunk_sz << 4) | (uint32_t)(c - '0'); has_hex = true; src++; }
            else if (c >= 'a' && c <= 'f') { chunk_sz = (chunk_sz << 4) | (10U + (uint32_t)(c - 'a')); has_hex = true; src++; }
            else if (c >= 'A' && c <= 'F') { chunk_sz = (chunk_sz << 4) | (10U + (uint32_t)(c - 'A')); has_hex = true; src++; }
            else break;
        }
        if (!has_hex) break;

        while (*src != '\0' && *src != '\n') src++;
        if (*src == '\n') src++;

        if (chunk_sz == 0U) break;

        for (uint32_t i = 0U; i < chunk_sz && *src != '\0'; i++) {
            *dst++ = *src++;
        }
    }
    *dst = '\0';
}

static const char* http_find_body(char* raw, int* out_status_code) {
    if (out_status_code) *out_status_code = 200;
    if (!raw) return "";

    if (str_starts_with_ci(raw, "HTTP/")) {
        bool is_chunked = header_has_chunked(raw);
        const char* sp = raw;
        while (*sp && *sp != ' ' && *sp != '\r' && *sp != '\n') sp++;
        if (*sp == ' ') {
            sp++;
            int code = 0;
            while (*sp >= '0' && *sp <= '9') {
                code = code * 10 + (*sp - '0');
                sp++;
            }
            if (out_status_code && code > 0) *out_status_code = code;
        }

        for (uint32_t i = 0U; raw[i] != '\0'; i++) {
            if (raw[i] == '\r' && raw[i + 1] == '\n' &&
                raw[i + 2] == '\r' && raw[i + 3] == '\n') {
                char* body = raw + i + 4;
                if (is_chunked) http_decode_chunked_in_place(body);
                return body;
            }
            if (raw[i] == '\n' && raw[i + 1] == '\n') {
                char* body = raw + i + 2;
                if (is_chunked) http_decode_chunked_in_place(body);
                return body;
            }
        }
    }
    return raw;
}

static void resolve_relative_url(const char* base_url, const char* href, char* out_url, uint32_t max_len) {
    if (!out_url || max_len == 0U) return;
    if (!href || *href == '\0') {
        *out_url = '\0';
        return;
    }

    if (str_starts_with_ci(href, "http://") ||
        str_starts_with_ci(href, "https://") ||
        str_starts_with_ci(href, "file://") ||
        str_starts_with_ci(href, "about:")) {
        uint32_t i = 0U;
        while (href[i] != '\0' && (i + 1U) != max_len) {
            out_url[i] = href[i];
            i++;
        }
        out_url[i] = '\0';
        return;
    }

    if (href[0 + 0] == '/' && href[0 + 1] == '/') {
        const char* scheme = (base_url && str_starts_with_ci(base_url, "https://")) ? "https:" : "http:";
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
    if (str_starts_with_ci(p, "http://")) scheme_len = 7U;
    else if (str_starts_with_ci(p, "https://")) scheme_len = 8U;

    if (scheme_len > 0U) {
        while (pos != scheme_len && (pos + 1U) != max_len) {
            out_url[pos] = p[pos];
            pos++;
        }
        while (p[pos] != '\0' && p[pos] != '/' && (pos + 1U) != max_len) {
            out_url[pos] = p[pos];
            pos++;
        }
    }

    if (*href != '/' && (pos + 1U) != max_len) {
        out_url[pos++] = '/';
    }
    uint32_t j = 0U;
    while (href[j] != '\0' && (pos + 1U) != max_len) {
        out_url[pos++] = href[j++];
    }
    out_url[pos] = '\0';
}

static bool is_self_closing_tag(const char* p) {
    while (*p != '\0' && *p != '>') {
        if (*p == '/' && *(p + 1) == '>') return true;
        p++;
    }
    return false;
}

static bool tag_matches(const char* p, const char* tag) {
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

static void extract_href_attr(const char* tag_start, char* out_href, size_t max_len) {
    if (!out_href || max_len == 0) return;
    *out_href = '\0';
    const char* p = tag_start;

    while (*p != '\0' && *p != '>') {
        if (str_starts_with_ci(p, "href")) {
            const char* q = p + 4;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == '=') {
                q++;
                while (*q == ' ' || *q == '\t') q++;
                char quote = 0;
                if (*q == '"' || *q == '\'') {
                    quote = *q++;
                }
                size_t idx = 0;
                while (*q != '\0' && *q != '>' && (idx + 1U) != max_len) {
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

/* --- Dynamisk dokumentbuffer (ubegrenset lengde, rullbar) --- */
static void doc_reset(void) {
    if (!g_doc_buf) {
        g_doc_buf = (char*)malloc(DOC_INIT_CAP);
        g_doc_cap = g_doc_buf ? DOC_INIT_CAP : 0U;
    }
    g_doc_len = 0U;
    g_cur_col = 0U;
    if (g_doc_buf && g_doc_cap > 0U) g_doc_buf[0 + 0] = '\0';
}

static void doc_emit_char(char c) {
    if (!g_doc_buf || g_doc_cap == 0U) return;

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

static void doc_emit_str(const char* s) {
    if (!s) return;
    for (uint32_t i = 0U; s[i] != '\0'; i++) {
        doc_emit_char(s[i]);
    }
}

static void doc_emit_hr(void) {
    if (g_cur_col > 0U) doc_emit_char('\n');
    uint32_t w = (g_wrap_cols > 4U) ? (g_wrap_cols - 2U) : 40U;
    for (uint32_t i = 0U; i < w; i++) doc_emit_char('-');
    doc_emit_char('\n');
}

static void doc_emit_mapped_byte(unsigned char ch) {
    switch (ch) {
        case 0xE6: doc_emit_str("ae"); break;
        case 0xC6: doc_emit_str("AE"); break;
        case 0xF8: doc_emit_char('o');  break;
        case 0xD8: doc_emit_char('O');  break;
        case 0xE5: doc_emit_char('a');  break;
        case 0xC5: doc_emit_char('A');  break;
        default:
            if (is_printable_ascii(ch) || ch == '\n') {
                doc_emit_char((char)ch);
            }
            break;
    }
}

static size_t decode_utf8_seq(const unsigned char* p) {
    if (p[0 + 0] == 0xC3U && p[0 + 1] != 0U) {
        switch (p[0 + 1]) {
            case 0xA6U: doc_emit_str("ae"); return 2;
            case 0x86U: doc_emit_str("AE"); return 2;
            case 0xB8U: doc_emit_char('o');  return 2;
            case 0x98U: doc_emit_char('O');  return 2;
            case 0xA5U: doc_emit_char('a');  return 2;
            case 0x85U: doc_emit_char('A');  return 2;
            case 0xA9U: doc_emit_char('e');  return 2;
            case 0xBCU: doc_emit_char('u');  return 2;
            default:    doc_emit_char('?');  return 2;
        }
    }
    if (p[0 + 0] == 0xE2U && p[0 + 1] == 0x80U && p[0 + 2] != 0U) {
        switch (p[0 + 2]) {
            case 0x93U:
            case 0x94U: doc_emit_char('-'); return 3;
            case 0x98U:
            case 0x99U: doc_emit_char('\''); return 3;
            case 0x9CU:
            case 0x9DU: doc_emit_char('"'); return 3;
            case 0xA2U: doc_emit_char('*'); return 3;
            default:    return 3;
        }
    }
    if (p[0 + 0] == 0xE2U && p[0 + 1] == 0x86U && p[0 + 2] == 0x92U) {
        doc_emit_str("->");
        return 3;
    }
    if ((p[0 + 0] & 0xE0U) == 0xC0U && p[0 + 1] != 0U) return 2;
    if ((p[0 + 0] & 0xF0U) == 0xE0U && p[0 + 1] != 0U && p[0 + 2] != 0U) return 3;
    if ((p[0 + 0] & 0xF8U) == 0xF0U && p[0 + 1] != 0U && p[0 + 2] != 0U && p[0 + 3] != 0U) return 4;
    return 0;
}

static size_t decode_and_emit_entity(const char* p, bool* last_was_space) {
    if (str_starts_with_ci(p, "&amp;"))    { doc_emit_char('&');  *last_was_space = false; return 5; }
    if (str_starts_with_ci(p, "&lt;"))     { doc_emit_char('<');  *last_was_space = false; return 4; }
    if (str_starts_with_ci(p, "&gt;"))     { doc_emit_char('>');  *last_was_space = false; return 4; }
    if (str_starts_with_ci(p, "&quot;"))   { doc_emit_char('"');  *last_was_space = false; return 6; }
    if (str_starts_with_ci(p, "&#39;") || str_starts_with_ci(p, "&apos;")) { doc_emit_char('\''); *last_was_space = false; return 5; }
    if (str_starts_with_ci(p, "&ndash;") || str_starts_with_ci(p, "&mdash;") || str_starts_with_ci(p, "&#8211;") || str_starts_with_ci(p, "&#8212;")) {
        doc_emit_char('-'); *last_was_space = false; return 7;
    }
    if (str_starts_with_ci(p, "&rarr;"))   { doc_emit_str("->"); *last_was_space = false; return 6; }
    if (str_starts_with_ci(p, "&copy;"))   { doc_emit_str("(c)"); *last_was_space = false; return 6; }
    if (str_starts_with_ci(p, "&nbsp;"))   {
        if (!(*last_was_space)) {
            doc_emit_char(' ');
            *last_was_space = true;
        }
        return 6;
    }
    if (str_starts_with_ci(p, "&oslash;")) { doc_emit_char('o'); *last_was_space = false; return 8; }
    if (str_starts_with_ci(p, "&aring;"))  { doc_emit_char('a'); *last_was_space = false; return 7; }
    if (str_starts_with_ci(p, "&aelig;"))  { doc_emit_str("ae"); *last_was_space = false; return 7; }
    return 0;
}

void html_parse_into_doc(const char* html, const char* base_url, uint32_t wrap_cols) {
    g_wrap_cols       = (wrap_cols >= 30U) ? wrap_cols : 60U;
    doc_reset();
    page_link_count   = 0U;
    page_title[0 + 0] = '\0';

    if (!html) return;

    const char* p = html;
    bool in_script      = false;
    bool in_style       = false;
    bool in_svg         = false;
    bool in_head        = false;
    bool in_title       = false;
    bool in_link        = false;
    bool last_was_space = true;
    uint32_t title_pos      = 0U;
    uint32_t link_label_pos = 0U;

    while (*p != '\0') {
        if (*p == '<') {
            p++;

            if (p[0 + 0] == '!' && p[0 + 1] == '-' && p[0 + 2] == '-') {
                p += 3;
                while (*p != '\0') {
                    if (p[0 + 0] == '-' && p[0 + 1] == '-' && p[0 + 2] == '>') {
                        p += 3;
                        break;
                    }
                    p++;
                }
                continue;
            }

            if (tag_matches(p, "body")) {
                in_script = false;
                in_style  = false;
                in_svg    = false;
                in_head   = false;
                in_title  = false;
            }

            if (*p == '/') {
                p++;
                if (tag_matches(p, "script"))      in_script = false;
                else if (tag_matches(p, "style"))  in_style  = false;
                else if (tag_matches(p, "svg"))    in_svg    = false;
                else if (tag_matches(p, "head"))   in_head   = false;
                else if (tag_matches(p, "title")) {
                    in_title = false;
                    page_title[title_pos] = '\0';
                } else if (tag_matches(p, "a")) {
                    if (in_link && page_link_count != MAX_PAGE_LINKS) {
                        page_links[page_link_count].label[link_label_pos] = '\0';
                        page_link_count++;
                        doc_emit_char(']');
                    }
                    in_link = false;
                } else if (tag_matches(p, "h1") || tag_matches(p, "h2") || tag_matches(p, "h3")) {
                    doc_emit_char('\n');
                    last_was_space = true;
                } else if (tag_matches(p, "p") || tag_matches(p, "div") ||
                           tag_matches(p, "li") || tag_matches(p, "tr") ||
                           tag_matches(p, "section") || tag_matches(p, "article")) {
                    if (!last_was_space && g_doc_len > 0U) {
                        doc_emit_char('\n');
                        last_was_space = true;
                    }
                }
            } else {
                if (tag_matches(p, "script"))     { if (!is_self_closing_tag(p)) in_script = true; }
                else if (tag_matches(p, "style")) { if (!is_self_closing_tag(p)) in_style  = true; }
                else if (tag_matches(p, "svg"))   { if (!is_self_closing_tag(p)) in_svg    = true; }
                else if (tag_matches(p, "head"))  { if (!is_self_closing_tag(p)) in_head   = true; }
                else if (tag_matches(p, "title")) {
                    in_title = true;
                    title_pos = 0U;
                } else if (tag_matches(p, "h1") || tag_matches(p, "h2") || tag_matches(p, "h3")) {
                    if (!last_was_space) doc_emit_char('\n');
                    doc_emit_str("## ");
                    last_was_space = true;
                } else if (tag_matches(p, "hr")) {
                    doc_emit_hr();
                    last_was_space = true;
                } else if (tag_matches(p, "a")) {
                    if (!in_script && !in_style && !in_svg && !in_head &&
                        page_link_count != MAX_PAGE_LINKS) {
                        char raw_href[255 + 1];
                        extract_href_attr(p, raw_href, sizeof(raw_href));
                        if (raw_href[0 + 0] != '\0' && raw_href[0 + 0] != '#') {
                            resolve_relative_url(base_url, raw_href,
                                                 page_links[page_link_count].url,
                                                 MAX_LINK_URL);
                            in_link = true;
                            link_label_pos = 0U;
                            doc_emit_str(" [");
                            uint32_t disp_num = page_link_count + 1U;
                            if (disp_num >= 10U) {
                                doc_emit_char((char)('0' + (disp_num / 10U)));
                            }
                            doc_emit_char((char)('0' + (disp_num % 10U)));
                            doc_emit_str(": ");
                            last_was_space = true;
                        }
                    }
                } else if (tag_matches(p, "br")) {
                    doc_emit_char('\n');
                    last_was_space = true;
} else if (tag_matches(p, "li")) {
if (!last_was_space) doc_emit_char('\n');
doc_emit_str(" * ");
last_was_space = true;
}
}
while (*p != '\0' && *p != '>') p++;
if (*p == '>') p++;
continue;
}
if (in_title) {
unsigned char ch = (unsigned char)*p;
if (is_printable_ascii(ch) && (title_pos + 1U) != MAX_PAGE_TITLE) {
page_title[title_pos++] = (char)ch;
}
p++;
continue;
}
if (in_script || in_style || in_svg || in_head) {
p++;
continue;
}
if (*p == '&') {
size_t consumed = decode_and_emit_entity(p, &last_was_space);
if (consumed != 0) {
p += consumed;
continue;
}
}
unsigned char ch = (unsigned char)*p;
if ((ch & ASCII_NON_BITMASK) != 0U) {
size_t ulen = decode_utf8_seq((const unsigned char*)p);
if (ulen > 0) {
last_was_space = false;
p += ulen;
continue;
}
}
if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
if (!last_was_space && g_doc_len != 0U) {
doc_emit_char(' ');
last_was_space = true;
}
p++;
continue;
}
if (in_link && (link_label_pos + 1U) != MAX_LINK_LABEL) {
if (is_printable_ascii(ch)) {
page_links[page_link_count].label[link_label_pos++] = (char)ch;
}
}
doc_emit_mapped_byte(ch);
last_was_space = false;
p++;
}
if (page_link_count > 0U) {
doc_emit_str("\n\n");
doc_emit_hr();
doc_emit_str("LENKER PAA SIDEN (Trykk 1-9, eller G + nummer + ENTER):\n");
for (uint32_t i = 0U; i < page_link_count; i++) {
doc_emit_str("  [");
uint32_t d = i + 1U;
if (d >= 10U) doc_emit_char((char)('0' + (d / 10U)));
doc_emit_char((char)('0' + (d % 10U)));
doc_emit_str("] ");
doc_emit_str(page_links[i].label[0 + 0] ? page_links[i].label : "(Uten tekst)");
doc_emit_str(" -> ");
doc_emit_str(page_links[i].url);
doc_emit_char('\n');
}
}
}
