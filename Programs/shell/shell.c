/* =======================================================================
 * FILE: Programs/shell/shell.c
 * DESCRIPTION: Pure Userland Graphical Shell using libwin, libwidget,
 *              libio, libmalloc and the shell-specific library libshell_cmd.a.
 * ======================================================================= */

#include "libwidget.h"
#include "shell_cmd.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void  window_user_create(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t farge, const char* tittel);
extern void  io_refresh_screen(void);
extern void  io_update_input(void);
extern int   io_has_new_key(void);
extern char  io_get_char(void);
extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

#define CMD_BUFFER_SIZE 256

static char*    gjeldende_ledetekst = NULL;
static char*    kommando_buffer     = NULL;
static uint32_t kommando_len        = 0;

static uint32_t str_len(const char* s) {
    uint32_t len = 0;
    while (s && *(s + len) != '\0') len++;
    return len;
}

/* Dynamisk ledetekst-allokator: viser '$' for vanlig bruker og '#' for root */
static void shell_oppdater_ledetekst(const char* mappe_navn) {
    const shell_service_api_t* api = shell_get_service_api();
    bool is_root = (api != NULL && api->is_root != NULL) ? api->is_root() : false;

    const char* base = (mappe_navn && *mappe_navn != '\0') ? mappe_navn : "COHAI-OS";
    uint32_t base_len = str_len(base);
    uint32_t ny_storrelse = base_len + 4U; /* "<navn>:$ \0" eller "<navn>:# \0" */

    char* ny_buf = (char*)malloc(ny_storrelse);
    if (!ny_buf) return;

    for (uint32_t i = 0; i < base_len; i++) {
        *(ny_buf + i) = *(base + i);
    }
    *(ny_buf + base_len + 0) = ':';
    *(ny_buf + base_len + 1) = is_root ? '#' : '$';
    *(ny_buf + base_len + 2) = ' ';
    *(ny_buf + base_len + 3) = '\0';

    if (gjeldende_ledetekst != NULL) {
        free(gjeldende_ledetekst);
    }
    gjeldende_ledetekst = ny_buf;
}

static bool shell_api_is_root_wrapper(void) {
    int ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(51) : "memory");
    return (ret == 1);
}

void main(void) {
    kommando_buffer = (char*)malloc(CMD_BUFFER_SIZE);
    if (kommando_buffer != NULL) {
        for (uint32_t i = 0; i < CMD_BUFFER_SIZE; i++) {
            *(kommando_buffer + i) = '\0';
        }
    }
    kommando_len = 0;

    /* Koble tjeneste-interfacet til det programspesifikke biblioteket libshell_cmd.a */
    shell_service_api_t service_api;
    service_api.print            = widget_textbox_print;
    service_api.put_char         = widget_textbox_put_char;
    service_api.clear            = widget_textbox_clear;
    service_api.refresh          = io_refresh_screen;
    service_api.set_prompt       = shell_oppdater_ledetekst;
    service_api.is_root          = shell_api_is_root_wrapper;
    service_api.register_command = NULL;
    shell_cmd_init(&service_api);

    shell_oppdater_ledetekst("COHAI-OS");

    window_user_create(180, 140, 500, 340, 0x00151515, "Cohai Event Terminalen");
    widget_user_add_textbox(0, 0, 0, 0, gjeldende_ledetekst);
    io_refresh_screen();

    while (1) {
        io_update_input();

        if (io_has_new_key()) {
            char c = io_get_char();

            if (c == '\n') {
                widget_textbox_put_char('\n');
                if (kommando_buffer != NULL) {
                    *(kommando_buffer + kommando_len) = '\0';
                    shell_cmd_execute_line(kommando_buffer);
                    for (uint32_t i = 0; i < CMD_BUFFER_SIZE; i++) {
                        *(kommando_buffer + i) = '\0';
                    }
                }
                kommando_len = 0;

                /* Skriv ut ny ledetekst bare dersom vi ikke venter på sudo-passord */
                if (!shell_cmd_is_waiting_password()) {
                    widget_textbox_print(gjeldende_ledetekst);
                }
                io_refresh_screen();
            }
            else if (c == '\b') {
                if (kommando_len > 0) {
                    kommando_len--;
                    if (kommando_buffer != NULL) {
                        *(kommando_buffer + kommando_len) = '\0';
                    }
                    widget_textbox_put_char('\b');
                    io_refresh_screen();
                }
            }
            else if (c >= ' ' && c <= '~') {
                if (kommando_buffer != NULL && kommando_len < (CMD_BUFFER_SIZE - 4)) {
                    *(kommando_buffer + kommando_len) = c;
                    kommando_len++;
                    *(kommando_buffer + kommando_len) = '\0';

                    /* Masker passord med '*' når sudo ber om passord */
                    if (shell_cmd_is_waiting_password()) {
                        widget_textbox_put_char('*');
                    } else {
                        widget_textbox_put_char(c);
                    }
                    io_refresh_screen();
                }
            }
        }
    }
}
