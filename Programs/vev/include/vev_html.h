#ifndef VEV_HTML_H
#define VEV_HTML_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

enum {
    VEV_HTML_MAX_LINKS      = 64U,
    VEV_HTML_MAX_URL_LEN    = 512U,
    VEV_HTML_MAX_LABEL_LEN  = 96U,
    VEV_HTML_MAX_TITLE_LEN  = 128U
};

typedef struct {
    char url[VEV_HTML_MAX_URL_LEN];
    char label[VEV_HTML_MAX_LABEL_LEN];
} vev_html_link_t;

/* Dokumenttilstand eies av vev_html-modulen og eksponeres via rene funksjoner */
void        vev_html_reset(void);
void        vev_html_append_text(const char* text);
void        vev_html_parse(const char* html, uint32_t byte_len, const char* base_url, uint32_t wrap_cols);

const char* vev_html_get_title(void);
char*       vev_html_get_doc_buffer(void);
uint32_t    vev_html_get_doc_length(void);

uint32_t    vev_html_get_link_count(void);
const vev_html_link_t* vev_html_get_link(uint32_t index);

#endif /* VEV_HTML_H */
