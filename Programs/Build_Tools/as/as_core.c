/* =======================================================================
 * FILE: Programs/Build_Tools/as/as_core.c
 * DESCRIPTION: 64-bit x86-64 To-Pass Assembler og ELF64-generator (100% dynamisk).
 * ======================================================================= */
#include "as_core.h"
#include <stddef.h>

extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

#define ELF_BASE_VADDR  0x00400000ULL
#define ELF_HDR_TOTAL   (64U + 56U) /* Elf64_Ehdr (64) + Elf64_Phdr (56) */

typedef struct {
    char*    name;
    uint32_t offset;
    bool     is_data;
} as_symbol_t;

typedef struct {
    uint8_t* data;
    uint32_t len;
    uint32_t cap;
} dyn_buf_t;

static as_symbol_t* g_syms     = NULL;
static uint32_t     g_sym_len  = 0;
static uint32_t     g_sym_cap  = 0;

static void dyn_init(dyn_buf_t* b, uint32_t init_cap) {
    b->data = (uint8_t*)malloc(init_cap);
    b->len  = 0;
    b->cap  = b->data ? init_cap : 0;
}

static void dyn_free(dyn_buf_t* b) {
    if (b->data) free(b->data);
    b->data = NULL;
    b->len  = 0;
    b->cap  = 0;
}

static bool dyn_emit8(dyn_buf_t* b, uint8_t v) {
    if (b->len + 1U > b->cap) {
        uint32_t ncap = (b->cap == 0) ? 256U : (b->cap * 2U);
        uint8_t* nbuf = (uint8_t*)malloc(ncap);
        if (!nbuf) return false;
        for (uint32_t i = 0; i < b->len; i++) *(nbuf + i) = *(b->data + i);
        if (b->data) free(b->data);
        b->data = nbuf;
        b->cap  = ncap;
    }
    *(b->data + b->len++) = v;
    return true;
}

static bool dyn_emit32(dyn_buf_t* b, uint32_t v) {
    return dyn_emit8(b, (uint8_t)(v & 0xFFU)) &&
           dyn_emit8(b, (uint8_t)((v >> 8) & 0xFFU)) &&
           dyn_emit8(b, (uint8_t)((v >> 16) & 0xFFU)) &&
           dyn_emit8(b, (uint8_t)((v >> 24) & 0xFFU));
}

static bool dyn_emit64(dyn_buf_t* b, uint64_t v) {
    return dyn_emit32(b, (uint32_t)(v & 0xFFFFFFFFULL)) &&
           dyn_emit32(b, (uint32_t)((v >> 32) & 0xFFFFFFFFULL));
}

static char to_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
}

static bool str_eq_ci(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (to_lower(*a) != to_lower(*b)) return false;
        a++; b++;
    }
    return *a == *b;
}

static void sym_reset(void) {
    for (uint32_t i = 0; i < g_sym_len; i++) {
        if (g_syms[i].name) free(g_syms[i].name);
        g_syms[i].name = NULL;
    }
    g_sym_len = 0;
}

static bool sym_add(const char* name, uint32_t offset, bool is_data) {
    if (g_sym_len + 1U > g_sym_cap) {
        uint32_t ncap = (g_sym_cap == 0) ? 32U : (g_sym_cap * 2U);
        as_symbol_t* nbuf = (as_symbol_t*)malloc(ncap * (uint32_t)sizeof(as_symbol_t));
        if (!nbuf) return false;
        for (uint32_t i = 0; i < g_sym_len; i++) nbuf[i] = g_syms[i];
        if (g_syms) free(g_syms);
        g_syms = nbuf;
        g_sym_cap = ncap;
    }
    uint32_t nlen = 0;
    while (*(name + nlen) != '\0') nlen++;
    char* copy = (char*)malloc(nlen + 1U);
    if (!copy) return false;
    for (uint32_t i = 0; i < nlen; i++) *(copy + i) = *(name + i);
    *(copy + nlen) = '\0';

    g_syms[g_sym_len].name    = copy;
    g_syms[g_sym_len].offset  = offset;
    g_syms[g_sym_len].is_data = is_data;
    g_sym_len++;
    return true;
}

static const as_symbol_t* sym_find(const char* name) {
    for (uint32_t i = 0; i < g_sym_len; i++) {
        if (str_eq_ci(g_syms[i].name, name)) return &g_syms[i];
    }
    return NULL;
}

static int parse_reg64(const char* tok) {
    if (str_eq_ci(tok, "rax")) return 0;
    if (str_eq_ci(tok, "rcx")) return 1;
    if (str_eq_ci(tok, "rdx")) return 2;
    if (str_eq_ci(tok, "rbx")) return 3;
    if (str_eq_ci(tok, "rsp")) return 4;
    if (str_eq_ci(tok, "rbp")) return 5;
    if (str_eq_ci(tok, "rsi")) return 6;
    if (str_eq_ci(tok, "rdi")) return 7;
    if (str_eq_ci(tok, "r8"))  return 8;
    if (str_eq_ci(tok, "r9"))  return 9;
    if (str_eq_ci(tok, "r10")) return 10;
    if (str_eq_ci(tok, "r11")) return 11;
    if (str_eq_ci(tok, "r12")) return 12;
    if (str_eq_ci(tok, "r13")) return 13;
    if (str_eq_ci(tok, "r14")) return 14;
    if (str_eq_ci(tok, "r15")) return 15;
    return -1;
}

static bool parse_imm64(const char* tok, uint64_t* out_val) {
    if (!tok || *tok == '\0') return false;
    bool neg = false;
    if (*tok == '-') { neg = true; tok++; }
    uint64_t val = 0;
    if (*(tok + 0) == '0' && (*(tok + 1) == 'x' || *(tok + 1) == 'X')) {
        tok += 2;
        if (*tok == '\0') return false;
        while (*tok != '\0') {
            char c = *tok++;
            val <<= 4;
            if (c >= '0' && c <= '9') val |= (uint64_t)(c - '0');
            else if (c >= 'a' && c <= 'f') val |= (uint64_t)(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') val |= (uint64_t)(c - 'A' + 10);
            else return false;
        }
    } else {
        while (*tok != '\0') {
            char c = *tok++;
            if (c < '0' || c > '9') return false;
            val = (val * 10ULL) + (uint64_t)(c - '0');
        }
    }
    *out_val = neg ? (uint64_t)(-(int64_t)val) : val;
    return true;
}


static bool parse_mem_rbp(const char* tok, int* out_reg, int32_t* out_disp) {
    if (!tok || *tok != '[') return false;
    const char* p = tok + 1;
    while (*p == ' ' || *p == '\t') p++;
    char rbuf[16];
    int ri = 0;
    while (*p && *p != ']' && *p != '+' && *p != '-' && *p != ' ' && ri < 15) {
        rbuf[ri++] = *p++;
    }
    rbuf[ri] = '\0';
    int reg = parse_reg64(rbuf);
    if (reg < 0) return false;
    while (*p == ' ' || *p == '\t') p++;
    int32_t disp = 0;
    if (*p == '+' || *p == '-') {
        int sign = (*p == '-') ? -1 : 1;
        p++;
        while (*p == ' ' || *p == '\t') p++;
        uint64_t val = 0;
        char nbuf[32];
        int ni = 0;
        while (*p && *p != ']' && *p != ' ' && ni < 31) nbuf[ni++] = *p++;
        nbuf[ni] = '\0';
        if (!parse_imm64(nbuf, &val)) return false;
        disp = (int32_t)val * sign;
    }
    while (*p == ' ' || *p == '\t') p++;
    if (*p != ']') return false;
    *out_reg = reg;
    *out_disp = disp;
    return true;
}

static bool emit_modrm_mem(dyn_buf_t* code, int reg_op, int base_reg, int32_t disp) {
    uint8_t mod = (disp == 0 && (base_reg & 7) != 5) ? 0x00 : 0x80;
    uint8_t modrm = (uint8_t)(mod | ((reg_op & 7) << 3) | (base_reg & 7));
    if (!dyn_emit8(code, modrm)) return false;
    if ((base_reg & 7) == 4) {
        if (!dyn_emit8(code, 0x24)) return false;
    }
    if (mod == 0x80) {
        if (!dyn_emit32(code, (uint32_t)disp)) return false;
    }
    return true;
}

static uint32_t mem_inst_extra_bytes(int base_reg, int32_t disp) {
    uint32_t sz = 1;
    if ((base_reg & 7) == 4) sz += 1;
    if (disp != 0 || (base_reg & 7) == 5) sz += 4;
    return sz;
}

static const char* skip_ws(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\r') p++;
    return p;
}

static const char* next_tok(const char* p, char* out, uint32_t max_len) {
    p = skip_ws(p);
    uint32_t i = 0;
    bool in_bracket = false;
    while (*p != '\0' && *p != '\n' && *p != ';') {
        if (*p == '[') in_bracket = true;
        if (!in_bracket && (*p == ' ' || *p == '\t' || *p == ',')) break;
        if (i + 1U < max_len) *(out + i++) = *p;
        if (*p == ']') in_bracket = false;
        p++;
    }
    *(out + i) = '\0';
    p = skip_ws(p);
    if (*p == ',') { p++; p = skip_ws(p); }
    return p;
}

static bool resolve_operand_val(const char* tok, uint64_t code_size, uint64_t* out_val) {
    if (parse_imm64(tok, out_val)) return true;
    const as_symbol_t* sym = sym_find(tok);
    if (!sym) return false;
    uint64_t file_off = ELF_HDR_TOTAL + (sym->is_data ? (code_size + sym->offset) : sym->offset);
    *out_val = ELF_BASE_VADDR + file_off;
    return true;
}

static bool encode_line(const char* line,
                        int pass,
                        uint32_t cur_code_off,
                        uint32_t cur_data_off,
                        uint64_t est_code_size,
                        bool* in_data_sec,
                        dyn_buf_t* code,
                        dyn_buf_t* data,
                        uint32_t* out_code_delta,
                        uint32_t* out_data_delta) {
    *out_code_delta = 0;
    *out_data_delta = 0;

    const char* p = skip_ws(line);
    if (*p == '\0' || *p == '\n' || *p == ';' || *p == '#') return true;

    char* t1 = (char*)malloc(128U);
    char* t2 = (char*)malloc(128U);
    char* t3 = (char*)malloc(128U);
    if (!t1 || !t2 || !t3) {
        if (t1) free(t1);
        if (t2) free(t2);
        if (t3) free(t3);
        return false;
    }

    p = next_tok(p, t1, 128U);
    if (*t1 == '\0') { free(t1); free(t2); free(t3); return true; }

    if (str_eq_ci(t1, ".data")) { *in_data_sec = true;  free(t1); free(t2); free(t3); return true; }
    if (str_eq_ci(t1, ".text")) { *in_data_sec = false; free(t1); free(t2); free(t3); return true; }

    uint32_t t1_len = 0;
    while (*(t1 + t1_len) != '\0') t1_len++;
    if (t1_len > 0 && *(t1 + t1_len - 1U) == ':') {
        *(t1 + t1_len - 1U) = '\0';
        if (pass == 0) {
            uint32_t off = *in_data_sec ? cur_data_off : cur_code_off;
            if (!sym_add(t1, off, *in_data_sec)) { free(t1); free(t2); free(t3); return false; }
        }
        p = next_tok(p, t1, 128U);
        if (*t1 == '\0') { free(t1); free(t2); free(t3); return true; }
    }

    bool ok = false;

    if (str_eq_ci(t1, "db")) {
        uint32_t d_cnt = 0;
        p = skip_ws(p);
        while (*p != '\0' && *p != '\n' && *p != ';') {
            if (*p == '"') {
                p++;
                while (*p != '\0' && *p != '"') {
                    uint8_t ch = (uint8_t)*p++;
                    if (ch == '\\' && *p != '\0') {
                        char esc = *p++;
                        if (esc == 'n') ch = 10;
                        else if (esc == 'r') ch = 13;
                        else if (esc == 't') ch = 9;
                        else if (esc == '0') ch = 0;
                        else ch = (uint8_t)esc;
                    }
                    if (pass == 1 && !dyn_emit8(data, ch)) goto done;
                    d_cnt++;
                }
                if (*p == '"') p++;
            } else {
                p = next_tok(p, t2, 128U);
                if (*t2 != '\0') {
                    uint64_t v = 0;
                    if (!parse_imm64(t2, &v)) goto done;
                    if (pass == 1 && !dyn_emit8(data, (uint8_t)(v & 0xFFULL))) goto done;
                    d_cnt++;
                }
            }
            p = skip_ws(p);
            if (*p == ',') { p++; p = skip_ws(p); }
        }
        *out_data_delta = d_cnt;
        ok = true;
        goto done;
    }

    if (str_eq_ci(t1, "nop")) {
        if (pass == 1 && !dyn_emit8(code, 0x90)) goto done;
        *out_code_delta = 1;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "hlt")) {
        if (pass == 1 && !dyn_emit8(code, 0xF4)) goto done;
        *out_code_delta = 1;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "ret")) {
        if (pass == 1 && !dyn_emit8(code, 0xC3)) goto done;
        *out_code_delta = 1;
        ok = true;
        goto done;
    }
    if (str_eq_ci(t1, "cqo")) {
        if (pass == 1 && (!dyn_emit8(code, 0x48) || !dyn_emit8(code, 0x99))) goto done;
        *out_code_delta = 2;
        ok = true;
        goto done;
    }

    p = next_tok(p, t2, 128U);
    p = next_tok(p, t3, 128U);

    if (str_eq_ci(t1, "int")) {
        uint64_t vec = 0;
        if (!parse_imm64(t2, &vec)) goto done;
        if (pass == 1 && (!dyn_emit8(code, 0xCD) || !dyn_emit8(code, (uint8_t)(vec & 0xFFULL)))) goto done;
*out_code_delta = 2;
ok = true;
goto done;
}
if (str_eq_ci(t1, "push") || str_eq_ci(t1, "pop")) {
int r = parse_reg64(t2);
if (r < 0) goto done;
bool is_push = str_eq_ci(t1, "push");
uint32_t sz = (r >= 8) ? 2U : 1U;
if (pass == 1) {
if (r >= 8 && !dyn_emit8(code, 0x41)) goto done;
uint8_t op = (uint8_t)((is_push ? 0x50 : 0x58) + (r & 7));
if (!dyn_emit8(code, op)) goto done;
}
*out_code_delta = sz;
ok = true;
goto done;
}
if (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "je") || str_eq_ci(t1, "jne") ||
    str_eq_ci(t1, "jl") || str_eq_ci(t1, "jle") || str_eq_ci(t1, "jg") || str_eq_ci(t1, "jge") ||
    str_eq_ci(t1, "call")) {
const as_symbol_t* sym = sym_find(t2);
uint64_t target_off = sym ? sym->offset : 0;
uint32_t inst_sz = (str_eq_ci(t1, "jmp") || str_eq_ci(t1, "call")) ? 5U : 6U;
int32_t rel = (int32_t)((int64_t)target_off - (int64_t)(cur_code_off + inst_sz));
if (pass == 1) {
if (!sym) goto done;
if (str_eq_ci(t1, "jmp")) {
if (!dyn_emit8(code, 0xE9) || !dyn_emit32(code, (uint32_t)rel)) goto done;
} else if (str_eq_ci(t1, "call")) {
if (!dyn_emit8(code, 0xE8) || !dyn_emit32(code, (uint32_t)rel)) goto done;
} else {
uint8_t cc = 0x84;
if (str_eq_ci(t1, "jne")) cc = 0x85;
else if (str_eq_ci(t1, "jl")) cc = 0x8C;
else if (str_eq_ci(t1, "jle")) cc = 0x8E;
else if (str_eq_ci(t1, "jg")) cc = 0x8F;
else if (str_eq_ci(t1, "jge")) cc = 0x8D;
if (!dyn_emit8(code, 0x0F) || !dyn_emit8(code, cc) || !dyn_emit32(code, (uint32_t)rel)) goto done;
}
}
*out_code_delta = inst_sz;
ok = true;
goto done;
}
if (str_eq_ci(t1, "imul")) {
int dst = parse_reg64(t2);
int src = parse_reg64(t3);
if (dst < 0 || src < 0) goto done;
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((src >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | ((dst & 7) << 3) | (src & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0xAF) || !dyn_emit8(code, modrm))) goto done;
*out_code_delta = 4;
ok = true;
goto done;
}
if (str_eq_ci(t1, "idiv")) {
int src = parse_reg64(t2);
if (src < 0) goto done;
uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | (7 << 3) | (src & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0xF7) || !dyn_emit8(code, modrm))) goto done;
*out_code_delta = 3;
ok = true;
goto done;
}
if (str_eq_ci(t1, "lea")) {
int dst = parse_reg64(t2);
int base_r = -1; int32_t disp = 0;
if (dst < 0 || !parse_mem_rbp(t3, &base_r, &disp)) goto done;
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x8D) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
if (str_eq_ci(t1, "movb")) {
int base_r = -1; int32_t disp = 0;
int src = parse_reg64(t3);
if (src >= 0 && parse_mem_rbp(t2, &base_r, &disp)) {
uint8_t rex = (uint8_t)(0x40 | ((src >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x88) || !emit_modrm_mem(code, src, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
goto done;
}
if (str_eq_ci(t1, "movzxb")) {
int dst = parse_reg64(t2);
int base_r = -1; int32_t disp = 0;
if (dst >= 0 && parse_mem_rbp(t3, &base_r, &disp)) {
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x0F) || !dyn_emit8(code, 0xB6) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
*out_code_delta = 3U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
goto done;
}
if (str_eq_ci(t1, "mov")) {
int base_r = -1; int32_t disp = 0;
if (parse_mem_rbp(t2, &base_r, &disp)) {
int src = parse_reg64(t3);
if (src < 0) goto done;
uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x89) || !emit_modrm_mem(code, src, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
int dst = parse_reg64(t2);
if (dst < 0) goto done;
if (parse_mem_rbp(t3, &base_r, &disp)) {
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 4 : 0) | ((base_r >= 8) ? 1 : 0));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x8B) || !emit_modrm_mem(code, dst, base_r, disp))) goto done;
*out_code_delta = 2U + mem_inst_extra_bytes(base_r, disp);
ok = true;
goto done;
}
int src = parse_reg64(t3);
if (src >= 0) {
uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((dst >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x89) || !dyn_emit8(code, modrm))) goto done;
*out_code_delta = 3;
ok = true;
goto done;
}
uint64_t imm = 0;
if (pass == 1 && !resolve_operand_val(t3, est_code_size, &imm)) goto done;
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 1 : 0));
uint8_t op  = (uint8_t)(0xB8 + (dst & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, op) || !dyn_emit64(code, imm))) goto done;
*out_code_delta = 10;
ok = true;
goto done;
}
if (str_eq_ci(t1, "add") || str_eq_ci(t1, "sub") || str_eq_ci(t1, "cmp")) {
int dst = parse_reg64(t2);
if (dst < 0) goto done;
int src = parse_reg64(t3);
if (src >= 0) {
uint8_t op = str_eq_ci(t1, "add") ? 0x01 : (str_eq_ci(t1, "sub") ? 0x29 : 0x39);
uint8_t rex = (uint8_t)(0x48 | ((src >= 8) ? 4 : 0) | ((dst >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | ((src & 7) << 3) | (dst & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, op) || !dyn_emit8(code, modrm))) goto done;
*out_code_delta = 3;
ok = true;
goto done;
}
uint64_t imm = 0;
if (!parse_imm64(t3, &imm)) goto done;
uint8_t ext = str_eq_ci(t1, "add") ? 0 : (str_eq_ci(t1, "sub") ? 5 : 7);
uint8_t rex = (uint8_t)(0x48 | ((dst >= 8) ? 1 : 0));
uint8_t modrm = (uint8_t)(0xC0 | (ext << 3) | (dst & 7));
if (pass == 1 && (!dyn_emit8(code, rex) || !dyn_emit8(code, 0x81) || !dyn_emit8(code, modrm) || !dyn_emit32(code, (uint32_t)imm))) goto done;
*out_code_delta = 7;
ok = true;
goto done;
}
done:
free(t1);
free(t2);
free(t3);
return ok;
}
static bool run_pass(const char* src,
uint32_t src_len,
int pass,
uint64_t est_code_size,
dyn_buf_t* code,
dyn_buf_t* data,
as_log_fn log_cb,
uint32_t* out_lines) {
bool in_data = false;
uint32_t c_off = 0, d_off = 0, line_no = 1;
uint32_t i = 0;
char* lbuf = (char*)malloc(512U);
if (!lbuf) return false;
while (i < src_len) {
uint32_t li = 0;
while (i < src_len && *(src + i) != '\n') {
if (li + 1U < 512U) *(lbuf + li++) = *(src + i);
i++;
}
*(lbuf + li) = '\0';
if (i < src_len && *(src + i) == '\n') i++;
uint32_t cd = 0, dd = 0;
if (!encode_line(lbuf, pass, c_off, d_off, est_code_size, &in_data, code, data, &cd, &dd)) {
if (log_cb) {
log_cb("Syntaksfeil paa linje: ");
log_cb(lbuf);
log_cb("\n");
}
free(lbuf);
return false;
}
c_off += cd;
d_off += dd;
if (pass == 0) line_no++;
}
free(lbuf);
if (out_lines && pass == 0) *out_lines = line_no;
return true;
}
static void write_u16_le(uint8_t* p, uint16_t v) {
*(p + 0) = (uint8_t)(v & 0xFFU);
*(p + 1) = (uint8_t)((v >> 8) & 0xFFU);
}
static void write_u32_le(uint8_t* p, uint32_t v) {
*(p + 0) = (uint8_t)(v & 0xFFU);
*(p + 1) = (uint8_t)((v >> 8) & 0xFFU);
*(p + 2) = (uint8_t)((v >> 16) & 0xFFU);
*(p + 3) = (uint8_t)((v >> 24) & 0xFFU);
}
static void write_u64_le(uint8_t* p, uint64_t v) {
write_u32_le(p + 0, (uint32_t)(v & 0xFFFFFFFFULL));
write_u32_le(p + 4, (uint32_t)((v >> 32) & 0xFFFFFFFFULL));
}
bool as_assemble_to_elf(const char* src_text,
uint32_t src_len,
as_log_fn log_cb,
uint8_t** out_elf_buf,
uint32_t* out_elf_size,
as_result_t* out_res) {
if (!src_text || src_len == 0 || !out_elf_buf || !out_elf_size) return false;
sym_reset();
dyn_buf_t code, data;
dyn_init(&code, 512U);
dyn_init(&data, 256U);
uint32_t lines = 0;
if (!run_pass(src_text, src_len, 0, 0, &code, &data, log_cb, &lines)) {
dyn_free(&code);
dyn_free(&data);
return false;
}
uint64_t est_code = (uint64_t)code.len;
if (!run_pass(src_text, src_len, 1, est_code, &code, &data, log_cb, NULL)) {
dyn_free(&code);
dyn_free(&data);
return false;
}
uint32_t payload_sz = code.len + data.len;
uint32_t total_sz   = ELF_HDR_TOTAL + payload_sz;
uint8_t* elf = (uint8_t*)malloc(total_sz);
if (!elf) {
dyn_free(&code);
dyn_free(&data);
return false;
}
for (uint32_t k = 0; k < total_sz; k++) *(elf + k) = 0;
/* 64-byte Elf64_Ehdr (100% endian-sikker uten struct-alignment-risiko) */
    write_u32_le(elf + 0, 0x464C457FU);
    write_u32_le(elf + 4, 0x00010102U);
    write_u16_le(elf + 16, 2);
    write_u16_le(elf + 18, 62);
    write_u32_le(elf + 20, 1);
    write_u64_le(elf + 24, ELF_BASE_VADDR + ELF_HDR_TOTAL);
    write_u64_le(elf + 32, 64);
    write_u16_le(elf + 52, 64);
    write_u16_le(elf + 54, 56);
    write_u16_le(elf + 56, 1);

    uint8_t* ph = elf + 64U;
    write_u32_le(ph + 0,  1);
    write_u32_le(ph + 4,  7);
    write_u64_le(ph + 8,  0);
    write_u64_le(ph + 16, ELF_BASE_VADDR);
    write_u64_le(ph + 24, ELF_BASE_VADDR);
    write_u64_le(ph + 32, total_sz);
    write_u64_le(ph + 40, total_sz);
    write_u64_le(ph + 48, 0x1000);

    for (uint32_t k = 0; k < code.len; k++) *(elf + ELF_HDR_TOTAL + k) = *(code.data + k);
    for (uint32_t k = 0; k < data.len; k++) *(elf + ELF_HDR_TOTAL + code.len + k) = *(data.data + k);

    *out_elf_buf  = elf;
    *out_elf_size = total_sz;

    if (out_res) {
        out_res->success         = true;
        out_res->lines_assembled = lines;
        out_res->code_bytes      = code.len;
        out_res->data_bytes      = data.len;
        out_res->symbol_count    = g_sym_len;
    }

    dyn_free(&code);
    dyn_free(&data);
    return true;
}
