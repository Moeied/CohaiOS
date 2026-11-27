/* =======================================================================
 * FILE: Programs/Build_Tools/edit/edit_core.h
 * DESCRIPTION: Pure text buffer & line management core for COHAI-OS EDIT.ELF.
 * ======================================================================= */
#ifndef EDIT_CORE_H
#define EDIT_CORE_H

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    char*    buf;
    uint32_t len;
    uint32_t cap;
    uint32_t cursor_line; /* 0-basert aktiv linje */
    bool     dirty;
} edit_doc_t;

bool     edit_doc_init(edit_doc_t* doc, uint32_t initial_cap);
void     edit_doc_free(edit_doc_t* doc);
void     edit_doc_clear(edit_doc_t* doc);
bool     edit_doc_load_bytes(edit_doc_t* doc, const uint8_t* data, uint32_t size);
uint32_t edit_doc_line_count(const edit_doc_t* doc);
bool     edit_doc_replace_line(edit_doc_t* doc, uint32_t line_idx, const char* text);
bool     edit_doc_insert_line(edit_doc_t* doc, uint32_t line_idx, const char* text);
bool     edit_doc_delete_line(edit_doc_t* doc, uint32_t line_idx);
bool     edit_doc_get_line(const edit_doc_t* doc, uint32_t line_idx, char* out_buf, uint32_t out_cap);

#endif /* EDIT_CORE_H */
