/* =======================================================================
 * FILE: Programs/shell/shell_cmd.c (DEL 1/3)
 * DESCRIPTION: Programspesifikt kommandobibliotek (libshell_cmd.a) for SHELL.ELF.
 * ======================================================================= */
#include "shell_cmd.h"
#include "user_net.h"
#include "user_fs.h"
#include <stddef.h>

extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

typedef struct {
    const char*          name;
    const char*          help;
    shell_cmd_handler_fn handler;
} shell_command_entry_t;

static shell_service_api_t   g_api;
static bool                  g_api_ready = false;
static shell_command_entry_t g_commands[SHELL_MAX_COMMANDS];
static uint32_t              g_command_count = 0;

/* Tilstand for interaktiv sudo-passordforespørsel */
static bool g_waiting_password = false;
static bool g_pending_sudo_su  = false;
static char g_pending_exec_path[8 * 16];
static char g_current_dir[8 * 16];

/* -----------------------------------------------------------------------
 * Syscall-portaler mot CohaiOS Kernel (INT 0x80)
 * ----------------------------------------------------------------------- */
static int sys_exec_program(const char* path, bool want_root, const char* password) {
    int ret = 0;
    asm volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(50), "b"(((uint64_t)(uintptr_t)path)), "c"((uint32_t)(want_root ? 1 : 0)), "d"(((uint64_t)(uintptr_t)password))
        : "memory"
    );
    return ret;
}

static bool sys_is_root(void) {
    int ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(51) : "memory");
    return (ret == 1);
}

static bool sys_sudo_elevate(const char* password) {
    int ret = 0;
    asm volatile (
        "int $0x80"
        : "=a"(ret)
        : "a"(52), "b"(((uint64_t)(uintptr_t)password))
        : "memory"
    );
    return (ret == 1);
}

static bool sys_make_dir(const char* path) {
    int ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(43), "b"(((uint64_t)(uintptr_t)path)) : "memory");
    return (ret == 1);
}

static bool sys_delete_file(const char* path) {
    int ret = 0;
    asm volatile ("int $0x80" : "=a"(ret) : "a"(44), "b"(((uint64_t)(uintptr_t)path)) : "memory");
    return (ret == 1);
}

/* -----------------------------------------------------------------------
 * Streng- og formateringshjelpere
 * ----------------------------------------------------------------------- */
static bool str_eq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

static void str_copy(char* dst, const char* src, uint32_t max_len) {
    if (!dst || max_len == 0) return;
    uint32_t i = 0;
    if (src) {
        while (*(src + i) != '\0' && i < (max_len - 1)) {
            *(dst + i) = *(src + i);
            i++;
        }
    }
    *(dst + i) = '\0';
}

static const char* skip_spaces(const char* s) {
    while (s && *s == ' ') s++;
    return s;
}

static void build_program_path(const char* input, char* out, uint32_t max_len) {
    const char* clean = skip_spaces(input);
    if (!clean || *clean == '\0') {
        str_copy(out, "", max_len);
        return;
    }

    if (*clean == '/') {
        str_copy(out, clean, max_len);
        return;
    }

    const char* prefix = "/Programs/";
    uint32_t pos = 0;
    while (*(prefix + pos) != '\0' && pos < (max_len - 1)) {
        *(out + pos) = *(prefix + pos);
        pos++;
    }

    bool has_dot = false;
    for (int i = 0; *(clean + i) != '\0' && pos < (max_len - 1); i++) {
        char c = *(clean + i);
        if (c == '.') has_dot = true;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        *(out + pos++) = c;
    }

    if (!has_dot) {
        const char* ext = ".ELF";
        for (int i = 0; *(ext + i) != '\0' && pos < (max_len - 1); i++) {
            *(out + pos++) = *(ext + i);
        }
    }
    *(out + pos) = '\0';
}

static void build_fs_path(const char* input, char* out, uint32_t max_len) {
    const char* clean = skip_spaces(input);
    if (!clean || *clean == '\0') {
        str_copy(out, g_current_dir, max_len);
        return;
    }
    if (*clean == '/') {
        str_copy(out, clean, max_len);
        return;
    }

    uint32_t pos = 0;
    for (int i = 0; *(g_current_dir + i) != '\0' && pos < (max_len - 1); i++) {
        *(out + pos++) = *(g_current_dir + i);
    }
    if (pos > 0 && *(out + pos - 1) != '/' && pos < (max_len - 1)) {
        *(out + pos++) = '/';
    }
    for (int i = 0; *(clean + i) != '\0' && pos < (max_len - 1); i++) {
        *(out + pos++) = *(clean + i);
    }
    *(out + pos) = '\0';
}

/* =======================================================================
 * FILE: Programs/shell/shell_cmd.c (DEL 2/3)
 * DESCRIPTION: Formatering, tjeneste-API og filsystemkommandoer.
 * ======================================================================= */

static void uint_to_str(uint32_t val, char* buf) {
    if (val == 0) {
        *(buf + 0) = '0';
        *(buf + 1) = '\0';
        return;
    }
    char tmp[8 * 2];
    int idx = 0;
    while (val > 0 && idx < 15) {
        *(tmp + idx++) = (char)('0' + (val % 10U));
        val /= 10U;
    }
    int out = 0;
    while (idx > 0) {
        *(buf + out++) = *(tmp + --idx);
    }
    *(buf + out) = '\0';
}

static void byte_to_hex(uint8_t val, char* buf) {
    static const char hex[] = "0123456789ABCDEF";
    *(buf + 0) = *(hex + ((val >> 4) & 0x0F));
    *(buf + 1) = *(hex + (val & 0x0F));
    *(buf + 2) = '\0';
}

static void format_ipv4(uint32_t ip, char* out) {
    char part[4 * 2];
    int pos = 0;
    for (int shift = 24; shift >= 0; shift -= 8) {
        uint8_t oct = (uint8_t)((ip >> shift) & 0xFFU);
        uint_to_str(oct, part);
        for (int i = 0; *(part + i) != '\0'; i++) *(out + pos++) = *(part + i);
        if (shift > 0) *(out + pos++) = '.';
    }
    *(out + pos) = '\0';
}

static bool parse_ipv4(const char* str, uint32_t* out_ip) {
    str = skip_spaces(str);
    if (!str || !out_ip) return false;

    uint32_t result = 0;
    for (int oct = 0; oct < 4; oct++) {
        if (*str < '0' || *str > '9') return false;
        uint32_t val = 0;
        while (*str >= '0' && *str <= '9') {
            val = val * 10U + (uint32_t)(*str - '0');
            if (val > 255U) return false;
            str++;
        }
        result = (result << 8) | val;
        if (oct < 3) {
            if (*str != '.') return false;
            str++;
        }
    }
    str = skip_spaces(str);
    if (*str != '\0') return false;
    *out_ip = result;
    return true;
}

/* -----------------------------------------------------------------------
 * Eksportert tjeneste-API (kan brukes av moduler og utvidelser)
 * ----------------------------------------------------------------------- */
static bool shell_register_command_impl(const char* name, const char* help_text, shell_cmd_handler_fn handler) {
    if (!name || !handler || g_command_count >= SHELL_MAX_COMMANDS) return false;

    for (uint32_t i = 0; i < g_command_count; i++) {
        if (str_eq(g_commands[i].name, name)) {
            g_commands[i].help    = help_text;
            g_commands[i].handler = handler;
            return true;
        }
    }

    g_commands[g_command_count].name    = name;
    g_commands[g_command_count].help    = help_text;
    g_commands[g_command_count].handler = handler;
    g_command_count++;
    return true;
}

const shell_service_api_t* shell_get_service_api(void) {
    return g_api_ready ? &g_api : NULL;
}

/* -----------------------------------------------------------------------
 * Standardkommandoer (Hjelp, Bruker, Filsystem)
 * ----------------------------------------------------------------------- */
static void cmd_help(const char* args) {
    (void)args;
    g_api.print("--- CohaiOS Shell Kommandoer ---\n");
    for (uint32_t i = 0; i < g_command_count; i++) {
        g_api.print("  ");
        g_api.print(g_commands[i].name);
        g_api.print(" - ");
        g_api.print(g_commands[i].help);
        g_api.print("\n");
    }
}

static void cmd_clear(const char* args) {
    (void)args;
    g_api.clear();
}

static void cmd_whoami(const char* args) {
    (void)args;
    if (sys_is_root()) {
        g_api.print("root (Sudo / Administrator)\n");
    } else {
        g_api.print("user (Standard bruker)\n");
    }
}

static void cmd_cd(const char* args) {
    const char* arg = skip_spaces(args);
    if (!arg || *arg == '\0' || str_eq(arg, "/") || str_eq(arg, "..")) {
        str_copy(g_current_dir, "/", sizeof(g_current_dir));
        g_api.set_prompt("COHAI-OS");
        return;
    }

    char ny_sti[8 * 16];
    build_fs_path(arg, ny_sti, sizeof(ny_sti));
    str_copy(g_current_dir, ny_sti, sizeof(g_current_dir));

    const char* navn = ny_sti;
    for (int i = 0; *(ny_sti + i) != '\0'; i++) {
        if (*(ny_sti + i) == '/' && *(ny_sti + i + 1) != '\0') {
            navn = ny_sti + i + 1;
        }
    }
    g_api.set_prompt(navn);
}

static void cmd_ls(const char* args) {
    char target_dir[8 * 16];
    build_fs_path(args, target_dir, sizeof(target_dir));

    ufs_entry_t entries[16 * 2];
    int count = ufs_list_dir(target_dir, entries, 32);
    if (count < 0) {
        g_api.print("FEIL: Kunne ikke lese mappe.\n");
        return;
    }

    char size_buf[8 * 2];
    for (int i = 0; i < count; i++) {
        if (entries[i].is_dir) {
            g_api.print("  [MAPPE] ");
            g_api.print(entries[i].name);
            g_api.print("\n");
        } else {
            uint_to_str(entries[i].size_bytes, size_buf);
            g_api.print("  [FIL]   ");
            g_api.print(entries[i].name);
            g_api.print("  (");
            g_api.print(size_buf);
            g_api.print(" B)\n");
        }
    }
}

static void cmd_mkdir(const char* args) {
    const char* arg = skip_spaces(args);
    if (!arg || *arg == '\0') {
        g_api.print("Bruk: mkdir <mappenavn>\n");
        return;
    }
    char full_path[8 * 16];
    build_fs_path(arg, full_path, sizeof(full_path));

    if (sys_make_dir(full_path)) {
        g_api.print("Mappe opprettet: ");
        g_api.print(full_path);
        g_api.print("\n");
    } else {
        g_api.print("FEIL: Tilgang nektet (krever sudo) eller mappen finnes.\n");
    }
}

static void cmd_rm(const char* args) {
    const char* arg = skip_spaces(args);
    if (!arg || *arg == '\0') {
        g_api.print("Bruk: rm <filnavn>\n");
        return;
    }
    char full_path[8 * 16];
    build_fs_path(arg, full_path, sizeof(full_path));

    if (sys_delete_file(full_path)) {
        g_api.print("Fil slettet: ");
        g_api.print(full_path);
        g_api.print("\n");
    } else {
        g_api.print("FEIL: Tilgang nektet (krever sudo) eller filen finnes ikke.\n");
    }
}

/* =======================================================================
 * FILE: Programs/shell/shell_cmd.c (DEL 3/3)
 * DESCRIPTION: Nettverk, prosessoppstart, sudo-autentisering og tolker.
 * ======================================================================= */

static void cmd_ipconfig(const char* args) {
    const char* arg = skip_spaces(args);
    bool renew = (arg && str_eq(arg, "/renew"));

    if (renew) {
        g_api.print("Fornyer IP-adresse via DHCP...\n");
        if (unet_dhcp_renew()) {
            g_api.print("DHCP fullfort.\n");
        } else {
            g_api.print("FEIL: DHCP feilet (krever sudo / root-privilegier).\n");
        }
    }

    unet_status_t st;
    for (uint32_t i = 0; i < sizeof(unet_status_t); i++) *(((uint8_t*)&st) + i) = 0;

    if (!unet_get_status(&st) || !st.has_device) {
        g_api.print("Ingen nettverksadapter funnet.\n");
        return;
    }

    char ip_buf[5 * 4];
    char hex_buf[2 * 2];
    g_api.print("Adapter : ");
    g_api.print(st.driver_name);
    g_api.print("\nMAC     : ");
    for (int i = 0; i < 6; i++) {
        byte_to_hex(st.mac[i], hex_buf);
        g_api.print(hex_buf);
        if (i < 5) g_api.print(":");
    }
    g_api.print("\nIPv4    : ");
    format_ipv4(st.ip_addr, ip_buf);
    g_api.print(ip_buf);
    g_api.print(st.dhcp_configured ? " (DHCP)\n" : " (Statisk)\n");
}

static void cmd_ping(const char* args) {
    uint32_t target_ip = 0;
    if (!parse_ipv4(args, &target_ip)) {
        g_api.print("Bruk: ping <ipv4-adresse>\n");
        return;
    }
    char ip_str[5 * 4];
    char num_str[8 * 2];
    format_ipv4(target_ip, ip_str);
    g_api.print("Pinger ");
    g_api.print(ip_str);
    g_api.print(":\n");

    for (int i = 0; i < 4; i++) {
        int32_t ticks = unet_ping(target_ip, 200);
        if (ticks >= 0) {
            uint_to_str(((uint64_t)(uintptr_t)ticks) * 10U, num_str);
            g_api.print("  Svar: tid=");
            g_api.print(num_str);
            g_api.print("ms\n");
        } else {
            g_api.print("  Tidsavbrudd.\n");
        }
        g_api.refresh();
    }
}


/* -----------------------------------------------------------------------
 * Utvikler- og filredigeringskommandoer (cat, write, append, hexdump)
 * ----------------------------------------------------------------------- */
static void cmd_cat(const char* args) {
    const char* arg = skip_spaces(args);
    if (!arg || *arg == '\0') {
        g_api.print("Bruk: cat <filnavn>\n");
        return;
    }
    char full_path[128];
    build_fs_path(arg, full_path, sizeof(full_path));

    int32_t sz = ufs_file_size(full_path);
    if (sz < 0) {
        g_api.print("FEIL: Fant ikke filen: ");
        g_api.print(full_path);
        g_api.print("\n");
        return;
    }
    if (sz == 0) {
        g_api.print("[Tom fil]\n");
        return;
    }

    extern void* malloc(uint32_t bytes);
    extern void  free(void* ptr);
    uint8_t* buf = (uint8_t*)malloc((uint32_t)sz + 2U);
    if (!buf) {
        g_api.print("FEIL: Ikke nok minne.\n");
        return;
    }
    int32_t n = ufs_read_file(full_path, buf, (uint32_t)sz);
    if (n > 0) {
        for (int32_t i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == '\r') continue;
            if ((c >= 32 && c <= 126) || c == '\n' || c == '\t') {
                g_api.put_char(c);
            } else {
                g_api.put_char('.');
            }
        }
        if (buf[n - 1] != '\n') g_api.put_char('\n');
    }
    free(buf);
}

static void cmd_write_common(const char* args, bool append_mode) {
    const char* p = skip_spaces(args);
    if (!p || *p == '\0') {
        g_api.print(append_mode ? "Bruk: append <filnavn> <linje>\n" : "Bruk: write <filnavn> <linje>\n");
        return;
    }
    char fname[64];
    uint32_t fi = 0;
    while (p[fi] != '\0' && p[fi] != ' ' && fi < (sizeof(fname) - 1U)) {
        fname[fi] = p[fi];
        fi++;
    }
    fname[fi] = '\0';
    const char* text = skip_spaces(p + fi);

    char full_path[128];
    build_fs_path(fname, full_path, sizeof(full_path));

    uint32_t tlen = 0;
    while (text && text[tlen] != '\0') tlen++;

    extern void* malloc(uint32_t bytes);
    extern void  free(void* ptr);

    uint32_t old_sz = 0;
    if (append_mode) {
        int32_t existing = ufs_file_size(full_path);
        if (existing > 0) old_sz = (uint32_t)existing;
    }

    uint32_t total = old_sz + tlen + 1U;
    uint8_t* buf = (uint8_t*)malloc(total + 1U);
    if (!buf) {
        g_api.print("FEIL: Ikke nok minne.\n");
        return;
    }

    if (old_sz > 0U) {
        ufs_read_file(full_path, buf, old_sz);
    }
    for (uint32_t i = 0; i < tlen; i++) {
        buf[old_sz + i] = (uint8_t)text[i];
    }
    buf[old_sz + tlen] = (uint8_t)'\n';

    bool ok = ufs_write_file(full_path, buf, total);
    free(buf);

    if (ok) {
        g_api.print(append_mode ? "La til linje i " : "Skrev til ");
        g_api.print(full_path);
        g_api.print("\n");
    } else {
        g_api.print("FEIL: Kunne ikke skrive fil (sjekk at mappen finnes).\n");
    }
}

static void cmd_write(const char* args)  { cmd_write_common(args, false); }
static void cmd_append(const char* args) { cmd_write_common(args, true); }

static void cmd_hexdump(const char* args) {
    const char* arg = skip_spaces(args);
    if (!arg || *arg == '\0') {
        g_api.print("Bruk: hexdump <filnavn>\n");
        return;
    }
    char full_path[128];
    build_fs_path(arg, full_path, sizeof(full_path));

    int32_t sz = ufs_file_size(full_path);
    if (sz <= 0) {
        g_api.print("FEIL: Tom eller manglende fil.\n");
        return;
    }

    extern void* malloc(uint32_t bytes);
    extern void  free(void* ptr);
    uint32_t show = ((uint32_t)sz > 256U) ? 256U : (uint32_t)sz;
    uint8_t* buf = (uint8_t*)malloc(show);
    if (!buf) return;

    int32_t n = ufs_read_file(full_path, buf, show);
    char hx[4];
    for (int32_t off = 0; off < n; off += 16) {
        byte_to_hex((uint8_t)((off >> 8) & 0xFF), hx); g_api.print(hx);
        byte_to_hex((uint8_t)(off & 0xFF), hx);        g_api.print(hx);
        g_api.print(": ");
        for (int32_t col = 0; col < 16; col++) {
            if (off + col < n) {
                byte_to_hex(buf[off + col], hx);
                g_api.print(hx);
                g_api.put_char(' ');
            } else {
                g_api.print("   ");
            }
        }
        g_api.print(" |");
        for (int32_t col = 0; col < 16 && (off + col) < n; col++) {
            uint8_t b = buf[off + col];
            g_api.put_char((b >= 32 && b <= 126) ? (char)b : '.');
        }
        g_api.print("|\n");
    }
    free(buf);
}

static void shell_write_cmdline(const char* args) {
    ufs_make_dir("/TMP");
    const char* a = skip_spaces(args);
    uint32_t len = 0;
    while (a && *(a + len) != '\0') len++;
    ufs_write_file("/TMP/CMDLINE.TXT", (const uint8_t*)(a ? a : ""), len);
}

static void cmd_run(const char* args) {
    const char* arg = skip_spaces(args);
    if (!arg || *arg == '\0') {
        g_api.print("Bruk: run <program> [argumenter]\n");
        return;
    }
    char* prog_name = (char*)malloc(128U);
    char* path      = (char*)malloc(256U);
    if (!prog_name || !path) {
        if (prog_name) free(prog_name);
        if (path) free(path);
        return;
    }
    uint32_t pi = 0;
    while (*(arg + pi) != '\0' && *(arg + pi) != ' ' && pi < 127U) {
        *(prog_name + pi) = *(arg + pi);
        pi++;
    }
    *(prog_name + pi) = '\0';

    build_program_path(prog_name, path, 256U);
    bool found = (ufs_file_size(path) > 0);

    if (!found && *(prog_name + 0) != '/') {
        char* bt_path = (char*)malloc(256U);
        if (bt_path) {
            const char* pfx = "/PROGRAMS/TOOLS/";
            uint32_t pos = 0;
            while (*(pfx + pos) != '\0') { *(bt_path + pos) = *(pfx + pos); pos++; }
            uint32_t k = 0;
            bool has_dot = false;
            while (*(prog_name + k) != '\0' && pos + 6U < 256U) {
                char c = *(prog_name + k++);
                if (c == '.') has_dot = true;
                if (c >= 'a' && c <= 'z') c = (char)(c - 32);
                *(bt_path + pos++) = c;
            }
            if (!has_dot) {
                *(bt_path + pos++) = '.';
                *(bt_path + pos++) = 'E';
                *(bt_path + pos++) = 'L';
                *(bt_path + pos++) = 'F';
            }
            *(bt_path + pos) = '\0';
            if (ufs_file_size(bt_path) > 0) {
                str_copy(path, bt_path, 256U);
                found = true;
            }
            free(bt_path);
        }
    }

    if (!found) {
        g_api.print("FEIL: Ukjent kommando eller program: ");
        g_api.print(prog_name);
        g_api.print("\n");
        free(prog_name);
        free(path);
        return;
    }

    shell_write_cmdline(arg + pi);
    bool as_root = sys_is_root();
    if (sys_exec_program(path, as_root, NULL) == 1) {
        g_api.print("Starter brukerprogram: ");
        g_api.print(path);
        g_api.print("\n");
    } else {
        g_api.print("FEIL: Kunne ikke starte programmet.\n");
    }
    free(prog_name);
    free(path);
}

static void cmd_sudo(const char* args) {
    const char* arg = skip_spaces(args);
    if (!arg || *arg == '\0') {
        g_api.print("Bruk: sudo <program> eller sudo su\n");
        return;
    }

    if (str_eq(arg, "su")) {
        if (sys_is_root()) {
            g_api.print("Allerede innlogget som root.\n");
            return;
        }
        g_pending_sudo_su          = true;
        *(g_pending_exec_path + 0) = '\0';
        g_waiting_password         = true;
        g_api.print("[sudo] passord for root: ");
        return;
    }

    char path[128];
    build_program_path(arg, path, sizeof(path));

    if (sys_is_root()) {
        if (sys_exec_program(path, true, NULL) == 1) {
            g_api.print("[root] Starter: ");
            g_api.print(path);
            g_api.print("\n");
        } else {
            g_api.print("FEIL: Fant ikke programmet i /PROGRAMS eller /PROGRAMS/BUILD_TOOLS.\n");
        }
        return;
    }

    g_pending_sudo_su = false;
    str_copy(g_pending_exec_path, path, sizeof(g_pending_exec_path));
    g_waiting_password = true;
    g_api.print("[sudo] passord for root: ");
}

/* -----------------------------------------------------------------------
 * Offentlig grensesnitt mot shell.c
 * ----------------------------------------------------------------------- */
void shell_cmd_init(const shell_service_api_t* api) {
    if (!api) return;
    g_api                  = *api;
    g_api.register_command = shell_register_command_impl;
    g_api_ready            = true;

    g_command_count    = 0;
    g_waiting_password = false;
    g_pending_sudo_su  = false;
    str_copy(g_current_dir, "/", sizeof(g_current_dir));

    shell_register_command_impl("help",     "Vis tilgjengelige kommandoer",           cmd_help);
    shell_register_command_impl("clear",    "Rens terminalvinduet",                   cmd_clear);
    shell_register_command_impl("whoami",   "Vis gjeldende bruker og privilegier",    cmd_whoami);
    shell_register_command_impl("cd",       "Bytt arbeidsmappe (f.eks. cd /SOUNDS)",  cmd_cd);
    shell_register_command_impl("ls",       "List filer og mapper i gjeldende mappe", cmd_ls);
    shell_register_command_impl("mkdir",    "Opprett ny mappe",                       cmd_mkdir);
    shell_register_command_impl("rm",       "Slett fil",                              cmd_rm);
    shell_register_command_impl("cat",      "Vis innholdet av en fil",                cmd_cat);
    shell_register_command_impl("write",    "Skriv tekst til fil (overskriver)",      cmd_write);
    shell_register_command_impl("append",   "Legg til ny linje i fil",                cmd_append);
    shell_register_command_impl("hexdump",  "Vis hex- og ASCII-dump av en fil",       cmd_hexdump);
    shell_register_command_impl("ipconfig", "Vis/forny nettverk (/renew krever sudo)",cmd_ipconfig);
    shell_register_command_impl("ping",     "Send ICMP ping til IPv4-adresse",        cmd_ping);
    shell_register_command_impl("run",      "Start program som vanlig bruker",        cmd_run);
    shell_register_command_impl("sudo",     "Kjor program som root eller 'sudo su'",  cmd_sudo);
}

bool shell_cmd_is_waiting_password(void) {
    return g_waiting_password;
}

void shell_cmd_execute_line(const char* line) {
    if (!g_api_ready) return;

    if (g_waiting_password) {
        g_waiting_password = false;
        const char* pw = line ? line : "";

        if (g_pending_sudo_su) {
            g_pending_sudo_su = false;
            if (sys_sudo_elevate(pw)) {
                g_api.set_prompt("root@COHAI-OS");
                g_api.print("Root-privilegier aktivert for denne terminalen.\n");
            } else {
                g_api.print("sudo: Feil passord.\n");
            }
        } else if (*(g_pending_exec_path + 0) != '\0') {
            int res = sys_exec_program(g_pending_exec_path, true, pw);
            if (res == 1) {
                g_api.print("Starter med root-privilegier: ");
                g_api.print(g_pending_exec_path);
                g_api.print("\n");
            } else if (res == -2) {
                g_api.print("sudo: Feil passord.\n");
            } else {
                g_api.print("FEIL: Fant ikke programmet i /PROGRAMS eller /PROGRAMS/BUILD_TOOLS.\n");
            }
            *(g_pending_exec_path + 0) = '\0';
        }
        return;
    }

    const char* trimmed = skip_spaces(line);
    if (!trimmed || *trimmed == '\0') return;

    char cmd_name[16 * 2];
    int i = 0;
    while (*(trimmed + i) != '\0' && *(trimmed + i) != ' ' && i < 31) {
        *(cmd_name + i) = *(trimmed + i);
        i++;
    }
    *(cmd_name + i) = '\0';
    const char* args = skip_spaces(trimmed + i);

    for (uint32_t c = 0; c < g_command_count; c++) {
        if (str_eq(g_commands[c].name, cmd_name)) {
            g_commands[c].handler(args);
            return;
        }
    }

    cmd_run(trimmed);
}
