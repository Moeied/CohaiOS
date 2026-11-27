/* =======================================================================
 * FILE: Programs/Build_Tools/edit/edit_core.c
 * DESCRIPTION: Dynamic text buffer operations for COHAI-OS EDIT.ELF.
 * ======================================================================= */
#include "edit_core.h"
#include <stddef.h>

extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

static uint32_t ec_strlen(const char* s) {
    uint32_t n = 0;
    if (!s) return 0;
    while (*(s + n) != '\0') n++;
    return n;
}

static bool ec_ensure_cap(edit_doc_t* doc, uint32_t needed) {
    if (!doc) return false;
    if (needed <= doc->cap) return true;
    uint32_t new_cap = (doc->cap > 0U) ? doc->cap : 1024U;
    while (new_cap < needed) new_cap *= 2U;
    char* nb = (char*)malloc(new_cap);
    if (!nb) return false;
    for (uint32_t i = 0; i < doc->len; i++) *(nb + i) = *(doc->buf + i);
    *(nb + doc->len) = '\0';
    if (doc->buf) free(doc->buf);
    doc->buf = nb;
    doc->cap = new_cap;
    return true;
}

bool edit_doc_init(edit_doc_t* doc, uint32_t initial_cap) {
    if (!doc) return false;
    uint32_t cap = (initial_cap < 256U) ? 256U : initial_cap;
    doc->buf = (char*)malloc(cap);
    if (!doc->buf) return false;
    *(doc->buf) = '\0';
    doc->len = 0;
    doc->cap = cap;
    doc->cursor_line = 0;
    doc->dirty = false;
    return true;
}

void edit_doc_free(edit_doc_t* doc) {
    if (!doc) return;
    if (doc->buf) free(doc->buf);
    doc->buf = NULL;
    doc->len = 0;
    doc->cap = 0;
    doc->cursor_line = 0;
    doc->dirty = false;
}

void edit_doc_clear(edit_doc_t* doc) {
    if (!doc || !doc->buf) return;
    *(doc->buf) = '\0';
    doc->len = 0;
    doc->cursor_line = 0;
    doc->dirty = false;
}

bool edit_doc_load_bytes(edit_doc_t* doc, const uint8_t* data, uint32_t size) {
    if (!doc) return false;
    if (!ec_ensure_cap(doc, size + 4U)) return false;
    uint32_t o = 0;
    for (uint32_t i = 0; i < size; i++) {
        uint8_t b = *(data + i);
        if (b == '\r') continue;
        *(doc->buf + o++) = (char)b;
    }
    *(doc->buf + o) = '\0';
    doc->len = o;
    doc->cursor_line = 0;
    doc->dirty = false;
    return true;
}

uint32_t edit_doc_line_count(const edit_doc_t* doc) {
    if (!doc || !doc->buf || doc->len == 0U) return 0;
    uint32_t lines = 1U;
    for (uint32_t i = 0; i < doc->len; i++) {
        if (*(doc->buf + i) == '\n' && (i + 1U) < doc->len) lines++;
    }
    return lines;
}

static bool ec_find_line_span(const edit_doc_t* doc, uint32_t line_idx, uint32_t* out_start, uint32_t* out_end) {
    if (!doc || !doc->buf) return false;
    uint32_t cur_line = 0;
    uint32_t pos = 0;
    while (pos <= doc->len) {
        uint32_t start = pos;
        while (pos < doc->len && *(doc->buf + pos) != '\n') pos++;
        uint32_t end = pos;
        if (cur_line == line_idx) {
            *out_start = start;
            *out_end   = end;
            return true;
        }
        if (pos >= doc->len) break;
        pos++; /* hopp over '\n' */
        cur_line++;
    }
    return false;
}

bool edit_doc_get_line(const edit_doc_t* doc, uint32_t line_idx, char* out_buf, uint32_t out_cap) {
    if (!doc || !out_buf || out_cap == 0U) return false;
    uint32_t s = 0, e = 0;
    if (!ec_find_line_span(doc, line_idx, &s, &e)) {
        *out_buf = '\0';
        return false;
    }
    uint32_t n = e - s;
    if (n >= out_cap) n = out_cap - 1U;
    for (uint32_t i = 0; i < n; i++) *(out_buf + i) = *(doc->buf + s + i);
    *(out_buf + n) = '\0';
    return true;
}

bool edit_doc_replace_line(edit_doc_t* doc, uint32_t line_idx, const char* text) {
    if (!doc || !text) return false;
    uint32_t tlen = ec_strlen(text);
    uint32_t lc = edit_doc_line_count(doc);

    if (line_idx >= lc) {
        /* Legg til nye linjer opp til line_idx */
        while (edit_doc_line_count(doc) < line_idx) {
            if (!ec_ensure_cap(doc, doc->len + 2U)) return false;
            if (doc->len > 0U && *(doc->buf + doc->len - 1U) != '\n') *(doc->buf + doc->len++) = '\n';
            *(doc->buf + doc->len++) = '\n';
            *(doc->buf + doc->len) = '\0';
        }
        uint32_t need_nl = (doc->len > 0U && *(doc->buf + doc->len - 1U) != '\n') ? 1U : 0U;
        if (!ec_ensure_cap(doc, doc->len + need_nl + tlen + 2U)) return false;
        if (need_nl) *(doc->buf + doc->len++) = '\n';
        for (uint32_t i = 0; i < tlen; i++) *(doc->buf + doc->len++) = *(text + i);
        *(doc->buf + doc->len++) = '\n';
        *(doc->buf + doc->len) = '\0';
        doc->dirty = true;
        return true;
    }

    uint32_t s = 0, e = 0;
    if (!ec_find_line_span(doc, line_idx, &s, &e)) return false;
    uint32_t old_span = e - s;
    uint32_t new_len = doc->len - old_span + tlen;
    if (!ec_ensure_cap(doc, new_len + 2U)) return false;

    if (tlen > old_span) {
        uint32_t diff = tlen - old_span;
        for (uint32_t i = doc->len + 1U; i > e; i--) {
            *(doc->buf + i - 1U + diff) = *(doc->buf + i - 1U);
        }
    } else if (tlen < old_span) {
        uint32_t diff = old_span - tlen;
        for (uint32_t i = e; i <= doc->len; i++) {
            *(doc->buf + i - diff) = *(doc->buf + i);
        }
    }
    for (uint32_t i = 0; i < tlen; i++) *(doc->buf + s + i) = *(text + i);
    doc->len = new_len;
    doc->dirty = true;
    return true;
}

bool edit_doc_insert_line(edit_doc_t* doc, uint32_t line_idx, const char* text) {
    if (!doc || !text) return false;
    uint32_t lc = edit_doc_line_count(doc);
    if (line_idx >= lc) return edit_doc_replace_line(doc, line_idx, text);

    uint32_t s = 0, e = 0;
    if (!ec_find_line_span(doc, line_idx, &s, &e)) return false;
    uint32_t tlen = ec_strlen(text);
    uint32_t ins = tlen + 1U;
    if (!ec_ensure_cap(doc, doc->len + ins + 2U)) return false;

    for (uint32_t i = doc->len + 1U; i > s; i--) {
        *(doc->buf + i - 1U + ins) = *(doc->buf + i - 1U);
    }
    for (uint32_t i = 0; i < tlen; i++) *(doc->buf + s + i) = *(text + i);
    *(doc->buf + s + tlen) = '\n';
    doc->len += ins;
    doc->dirty = true;
    return true;
}

bool edit_doc_delete_line(edit_doc_t* doc, uint32_t line_idx) {
    if (!doc) return false;
    uint32_t s = 0, e = 0;
    if (!ec_find_line_span(doc, line_idx, &s, &e)) return false;
    uint32_t del_end = (e < doc->len && *(doc->buf + e) == '\n') ? (e + 1U) : e;
    uint32_t diff = del_end - s;
    for (uint32_t i = del_end; i <= doc->len; i++) {
        *(doc->buf + i - diff) = *(doc->buf + i);
    }
    doc->len -= diff;
    doc->dirty = true;
    return true;
}
