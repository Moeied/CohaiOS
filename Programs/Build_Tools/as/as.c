/* =======================================================================
 * FILE: Programs/Build_Tools/as/as.c (DEL 1/5)
 * DESCRIPTION: Brukerland-grensesnitt for COHAI-OS x86-64 Assembler (AS.ELF).
 * ======================================================================= */
#include "as_core.h"
#include "libwidget.h"
#include "user_fs.h"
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

static void log_msg(const char* s) {
    widget_textbox_print(s);
    io_refresh_screen();
}

static void print_u32(uint32_t v) {
    if (v == 0) {
        log_msg("0");
        return;
    }
    char* tmp = (char*)malloc(16U);
    char* out = (char*)malloc(16U);
    if (!tmp || !out) {
        if (tmp) free(tmp);
        if (out) free(out);
        return;
    }
    int idx = 0;
    while (v > 0 && idx < 15) {
        *(tmp + idx++) = (char)('0' + (v % 10U));
        v /= 10U;
    }
    int o = 0;
    while (idx > 0) {
        *(out + o++) = *(tmp + --idx);
    }
    *(out + o) = '\0';
    log_msg(out);
    free(tmp);
    free(out);
}

static char* make_vfs_path(const char* in) {
    if (!in) return NULL;
    while (*in == ' ') in++;

    uint32_t in_len = 0;
    while (*(in + in_len) != '\0') in_len++;
    if (in_len == 0) return NULL;

    if (*in == '/') {
        char* res = (char*)malloc(in_len + 1U);
        if (!res) return NULL;
        for (uint32_t i = 0; i < in_len; i++) *(res + i) = *(in + i);
        *(res + in_len) = '\0';
        return res;
    }

    const char* pfx = "/PROGRAMS/";
    uint32_t pfx_len = 10U;
    char* res = (char*)malloc(pfx_len + in_len + 1U);
    if (!res) return NULL;

    for (uint32_t i = 0; i < pfx_len; i++) *(res + i) = *(pfx + i);
    for (uint32_t i = 0; i < in_len; i++) {
        char c = *(in + i);
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        *(res + pfx_len + i) = c;
    }
    *(res + pfx_len + in_len) = '\0';
    return res;
}

static bool split_two_tokens(const char* line, char** out_a1, char** out_a2) {
    *out_a1 = NULL;
    *out_a2 = NULL;
    if (!line) return false;

    const char* p = line;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    const char* s1 = p;
    while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
    uint32_t l1 = (uint32_t)(p - s1);

    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    const char* s2 = p;
    while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
    uint32_t l2 = (uint32_t)(p - s2);

    if (l1 == 0 || l2 == 0) return false;

    char* a1 = (char*)malloc(l1 + 1U);
    char* a2 = (char*)malloc(l2 + 1U);
    if (!a1 || !a2) {
        if (a1) free(a1);
        if (a2) free(a2);
        return false;
    }
    for (uint32_t i = 0; i < l1; i++) *(a1 + i) = *(s1 + i);
    *(a1 + l1) = '\0';
    for (uint32_t i = 0; i < l2; i++) *(a2 + i) = *(s2 + i);
    *(a2 + l2) = '\0';

    *out_a1 = a1;
    *out_a2 = a2;
    return true;
}

static void run_assemble(const char* in_arg, const char* out_arg) {
    char* src_path = make_vfs_path(in_arg);
    char* dst_path = make_vfs_path(out_arg);
    if (!src_path || !dst_path) {
        if (src_path) free(src_path);
        if (dst_path) free(dst_path);
        log_msg("FEIL: Ugyldig filsti.\n");
        return;
    }

    log_msg("Leser kildefil: ");
    log_msg(src_path);
    log_msg("\n");

    int32_t sz = ufs_file_size(src_path);
    if (sz <= 0) {
        log_msg("FEIL: Fant ikke kildefilen eller filen er tom.\n");
        free(src_path);
        free(dst_path);
        return;
    }

    char* src = (char*)malloc((uint32_t)sz + 1U);
    if (!src) {
        log_msg("FEIL: Ikke nok minne til kildefil.\n");
        free(src_path);
        free(dst_path);
        return;
    }

    int32_t r = ufs_read_file(src_path, (uint8_t*)src, (uint32_t)sz);
    if (r <= 0) {
        log_msg("FEIL: Kunne ikke lese kildefilen.\n");
        free(src);
        free(src_path);
        free(dst_path);
        return;
    }
    *(src + r) = '\0';

    uint8_t* elf = NULL;
    uint32_t elf_sz = 0;
    as_result_t res;
    if (!as_assemble_to_elf(src, (uint32_t)r, log_msg, &elf, &elf_sz, &res)) {
        free(src);
        free(src_path);
        free(dst_path);
        return;
    }

    if (ufs_write_file(dst_path, elf, elf_sz)) {
        log_msg("OK! Skrev ELF64-fil: ");
        log_msg(dst_path);
        log_msg(" (");
        print_u32(elf_sz);
        log_msg(" B, kode=");
        print_u32(res.code_bytes);
        log_msg(" B, data=");
        print_u32(res.data_bytes);
        log_msg(" B, symboler=");
        print_u32(res.symbol_count);
        log_msg(")\n");
    } else {
        log_msg("FEIL: Kunne ikke skrive maalfilen.\n");
    }

    free(elf);
    free(src);
    free(src_path);
    free(dst_path);
}

void main(void) {
    window_user_create(220, 160, 480, 280, 0x00121820, "COHAI-OS x86-64 Assembler (AS.ELF)");
    widget_user_add_textbox(0, 0, 0, 0, "COHAI-OS AS v0.1\n");
    io_refresh_screen();

    int32_t cmd_sz = ufs_file_size("/TMP/CMDLINE.TXT");
    if (cmd_sz > 0) {
        char* cmd = (char*)malloc((uint32_t)cmd_sz + 1U);
        if (cmd) {
            int32_t n = ufs_read_file("/TMP/CMDLINE.TXT", (uint8_t*)cmd, (uint32_t)cmd_sz);
            if (n > 0) {
                *(cmd + n) = '\0';
                ufs_write_file("/TMP/CMDLINE.TXT", (const uint8_t*)"", 0);

                char* a1 = NULL;
                char* a2 = NULL;
                if (split_two_tokens(cmd, &a1, &a2)) {
                    run_assemble(a1, a2);
                    free(a1);
                    free(a2);
                    free(cmd);
                    while (1) {
                        io_update_input();
                        io_refresh_screen();
                    }
                }
            }
            free(cmd);
        }
    }

    log_msg("Bruk: <kilde.asm> <maal.elf> og trykk Enter\n> ");
    uint32_t line_cap = 256U;
    uint32_t len = 0;
    char* line = (char*)malloc(line_cap);

    while (1) {
        io_update_input();
        if (io_has_new_key()) {
            char c = io_get_char();
            if (c == '\n') {
                if (line) *(line + len) = '\0';
                widget_textbox_put_char('\n');
                char* a1 = NULL;
                char* a2 = NULL;
                if (line && split_two_tokens(line, &a1, &a2)) {
                    run_assemble(a1, a2);
                    free(a1);
                    free(a2);
                }
                len = 0;
                log_msg("> ");
            } else if (c == '\b' && len > 0) {
                len--;
                widget_textbox_put_char('\b');
                io_refresh_screen();
            } else if (c >= ' ' && c <= '~' && line && (len + 1U) < line_cap) {
                *(line + len++) = c;
                widget_textbox_put_char(c);
                io_refresh_screen();
            }
        }
    }
}
