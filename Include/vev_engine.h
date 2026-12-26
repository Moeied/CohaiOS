#ifndef VEV_ENGINE_H
#define VEV_ENGINE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* =======================================================================
 * FILE: Include/vev_engine.h
 * DESCRIPTION: ABI-kontrakt for Vev Nettleser-motoren i /LibSys/ (VEV_ENG.ELF)
 *              og dens utskiftbare delmoduler:
 *                - VEV_NET.ELF  (HTTP/HTTPS & URL-motor)
 *                - VEV_HTML.ELF (HTML/DOM & Script-parser)
 *                - VEV_JS.ELF   (JavaScript-tolker & DOM-bindinger)
 *                - VEV_REND.ELF (2D-layout, rulling & klikk-hitboxes)
 * ======================================================================= */

#define VEV_ENGINE_ABI_VERSION 1U

enum {
    VEV_ENG_MAX_URL_LEN       = 1024U,
    VEV_ENG_MAX_TITLE_LEN     = 128U,
    VEV_ENG_MAX_STATUS_LEN    = 128U,
    VEV_ENG_MAX_SCRIPTS       = 16U,
    VEV_ENG_MAX_SCRIPT_BYTES  = 16384U
};

/* Vertstjenester som VEV.ELF leverer til motoren og alle sub-moduler */
typedef struct {
    uint32_t abi_version;

    /* Minneallokering i aktiv PID */
    void*    (*malloc_fn)(size_t bytes);
    void     (*free_fn)(void* ptr);

    /* Filsystem & Nettverk */
    uint32_t (*get_file_size_fn)(const char* path);
    uint8_t* (*read_file_fn)(const char* path);
    int32_t  (*http_request_fn)(const char* url, uint8_t* out_buf, uint32_t max_len, uint32_t* out_len);
    int32_t  (*http_fetch_fn)(const char* url);
    int32_t  (*http_read_staged_fn)(uint8_t* out_buf, uint32_t buf_cap);

    /* UI & Skjermoppfrisking */
    void     (*textbox_clear_fn)(void);
    void     (*textbox_print_fn)(const char* text);
    void     (*textbox_put_char_fn)(char c);
    void     (*textbox_set_color_fn)(uint32_t fg, uint32_t bg);
    void     (*textbox_set_scale_fn)(uint32_t scale);
    void     (*widget_set_bounds_fn)(uint32_t widget_id, uint32_t x, uint32_t y, uint32_t w, uint32_t h);
    void     (*get_win_origin_fn)(uint32_t* out_x, uint32_t* out_y);
    void     (*refresh_screen_fn)(void);

    /* Dynamisk modul-laster (for sub-moduler i /LibSys/) */
    void*    (*dl_open_fn)(const char* path, void* host_ctx);
    void     (*dl_close_fn)(void* api_ptr);
} vev_host_services_t;

/* Fremdrifts-callback til UI */
typedef void (*vev_eng_progress_cb_t)(uint32_t percent, const char* status_text, const char* active_url);

/* 1. Sub-modul API: VEV_NET.ELF */
typedef struct {
    uint32_t abi_version;
    bool     (*fetch_url)(const char* url,
                          vev_eng_progress_cb_t progress_cb,
                          uint8_t** out_body,
                          uint32_t* out_body_len,
                          int32_t*  out_http_status,
                          char*     out_final_url,
                          uint32_t  final_url_cap,
                          char*     out_diag_msg,
                          uint32_t  diag_cap);
} vev_net_api_t;

/* 2. Sub-modul API: VEV_HTML.ELF */
typedef struct {
    uint32_t abi_version;
    void        (*reset)(void);
    void        (*parse)(const char* html, uint32_t byte_len, const char* base_url, uint32_t wrap_cols);
    void        (*append_text)(const char* text);
    const char* (*get_title)(void);
    void        (*set_title)(const char* new_title);
    char*       (*get_doc_buffer)(void);
    uint32_t    (*get_doc_length)(void);
    uint32_t    (*get_link_count)(void);
    bool        (*get_link)(uint32_t index, char* out_url, uint32_t url_cap, char* out_label, uint32_t label_cap);
    uint32_t    (*get_script_count)(void);
    const char* (*get_script_code)(uint32_t index, uint32_t* out_len);
    bool        (*set_element_text)(const char* elem_id, const char* new_text);
} vev_html_api_t;

/* 3. Sub-modul API: VEV_JS.ELF (JavaScript-motor) */
typedef struct {
    uint32_t abi_version;
    void        (*reset_context)(void);
    bool        (*eval)(const char* code, uint32_t code_len, vev_html_api_t* dom_api);
    const char* (*get_last_alert)(void);
    const char* (*get_console_log)(void);
} vev_js_api_t;

/* 4. Sub-modul API: VEV_REND.ELF */
typedef struct {
    uint32_t abi_version;
    void    (*init)(void);
    void    (*set_viewport)(uint32_t x, uint32_t y, uint32_t w, uint32_t h);
    void    (*draw)(const char* title,
                    const char* status,
                    const char* doc_buf,
                    uint32_t doc_len,
                    uint32_t scroll_line,
                    uint32_t* out_total_lines,
                    uint32_t* out_visible_lines);
    int32_t (*hit_test_link)(int32_t mouse_x, int32_t mouse_y);
} vev_render_api_t;

/* 5. Hovedmotor API: VEV_ENG.ELF */
typedef struct {
    uint32_t abi_version;

    bool        (*navigate)(const char* url,
                            uint32_t wrap_cols,
                            vev_eng_progress_cb_t progress_cb,
                            char* out_final_url,
                            uint32_t final_url_cap,
                            char* out_status,
                            uint32_t status_cap);

    void        (*load_html_string)(const char* html,
                                    uint32_t len,
                                    const char* base_url,
                                    uint32_t wrap_cols);

    bool        (*exec_js)(const char* code, uint32_t len);

    void        (*set_viewport)(uint32_t x, uint32_t y, uint32_t w, uint32_t h);
    void        (*render)(const char* status_text,
                          uint32_t scroll_line,
                          uint32_t* out_total_lines,
                          uint32_t* out_visible_lines);
    int32_t     (*hit_test_link)(int32_t mouse_x, int32_t mouse_y);

    const char* (*get_title)(void);
    uint32_t    (*get_link_count)(void);
    bool        (*get_link)(uint32_t index, char* out_url, uint32_t url_cap, char* out_label, uint32_t label_cap);
    const char* (*get_js_console)(void);
    bool        (*has_js_engine)(void);

    void        (*shutdown)(void);
} vev_engine_api_t;

#endif /* VEV_ENGINE_H */
