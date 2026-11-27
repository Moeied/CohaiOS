#include "cc_core.h"
#include "user_fs.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void  widget_textbox_print(const char* tekst);
extern void  io_refresh_screen(void);
extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

static void cli_log(const char* msg) {
    if (!msg) return;
    widget_textbox_print(msg);
    io_refresh_screen();
}

static void trim_ws(char* s) {
    if (!s) return;
    uint32_t len = 0;
    while (s[len]) len++;
    while (len > 0 && (s[len - 1U] == ' ' || s[len - 1U] == '\t' || s[len - 1U] == '\r' || s[len - 1U] == '\n')) {
        s[--len] = '\0';
    }
}

int main(void) {
    char* cmd = (char*)malloc(256U);
    char* auto_out = (char*)malloc(256U);
    if (!cmd || !auto_out) return 1;
    for (uint32_t i = 0; i < 256U; i++) { cmd[i] = '\0'; auto_out[i] = '\0'; }

    int32_t csz = ufs_file_size("/TMP/CMDLINE.TXT");
    if (csz <= 0) {
        cli_log("[CC] Bruk: CC.ELF <fil.c> [ut.elf]\n");
        free(cmd); free(auto_out);
        return 1;
    }
    uint32_t to_rd = (csz < 250) ? (uint32_t)csz : 250U;
    int32_t rd = ufs_read_file("/TMP/CMDLINE.TXT", (uint8_t*)cmd, to_rd);
    if (rd <= 0) {
        cli_log("[CC] Klarte ikke lese /TMP/CMDLINE.TXT\n");
        free(cmd); free(auto_out);
        return 1;
    }
    cmd[rd] = '\0';
    trim_ws(cmd);

    char* in_path = cmd;
    while (*in_path == ' ' || *in_path == '\t') in_path++;
    if (*in_path == '\0') {
        cli_log("[CC] Ingen kildefil oppgitt.\n");
        free(cmd); free(auto_out);
        return 1;
    }

    char* out_path = NULL;
    char* p = in_path;
    while (*p && *p != ' ' && *p != '\t') p++;
    if (*p != '\0') {
        *p++ = '\0';
        while (*p == ' ' || *p == '\t') p++;
        if (*p != '\0') out_path = p;
    }

    if (!out_path) {
        uint32_t i = 0;
        while (in_path[i] && i < 245U) { auto_out[i] = in_path[i]; i++; }
        auto_out[i] = '\0';
        int dot = -1;
        for (uint32_t j = 0; auto_out[j]; j++) {
            if (auto_out[j] == '.') dot = (int)j;
        }
        if (dot >= 0) auto_out[dot] = '\0';
        uint32_t k = 0;
        while (auto_out[k]) k++;
        auto_out[k++] = '.'; auto_out[k++] = 'E'; auto_out[k++] = 'L'; auto_out[k++] = 'F'; auto_out[k] = '\0';
        out_path = auto_out;
    }

    int32_t src_sz = ufs_file_size(in_path);
    if (src_sz <= 0) {
        cli_log("[CC] Fant ikke kildefil: ");
        cli_log(in_path);
        cli_log("\n");
        free(cmd); free(auto_out);
        return 1;
    }

    char* src_buf = (char*)malloc((uint32_t)src_sz + 4U);
    if (!src_buf) { free(cmd); free(auto_out); return 1; }
    int32_t srd = ufs_read_file(in_path, (uint8_t*)src_buf, (uint32_t)src_sz);
    if (srd <= 0) { free(src_buf); free(cmd); free(auto_out); return 1; }
    src_buf[srd] = '\0';

    cli_log("[CC] Kompilerer ");
    cli_log(in_path);
    cli_log(" -> ");
    cli_log(out_path);
    cli_log(" ...\n");

    uint8_t* elf_buf = NULL;
    uint32_t elf_sz = 0;
    cc_result_t res;
    if (!cc_compile_to_elf(src_buf, (uint32_t)srd, cli_log, &elf_buf, &elf_sz, &res)) {
        cli_log("[CC] Kompilering feilet.\n");
        free(src_buf); free(cmd); free(auto_out);
        return 1;
    }
    free(src_buf);

    if (!ufs_write_file(out_path, elf_buf, elf_sz)) {
        cli_log("[CC] Klarte ikke lagre ELF-fil.\n");
        free(elf_buf); free(cmd); free(auto_out);
        return 1;
    }
    free(elf_buf);
    free(cmd);
    free(auto_out);

    cli_log("[CC] SUKSESS! Ferdig ELF generert.\n");
    return 0;
}
