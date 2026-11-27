#include "cc_core.h"
#include "user_fs.h"
#include <stddef.h>

extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);

typedef struct {
    char    name[63 + 1];
    char    val[127 + 1];
    int64_t num_val;
    bool    is_num;
} cc_macro_t;

static cc_macro_t* g_macros     = NULL;
static uint32_t    g_macro_cnt  = 0;
static uint32_t    g_macro_cap  = 0;

static uint32_t c_strlen(const char* s) {
    uint32_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static bool c_streq(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        if (*a != *b) return false;
        a++; b++;
    }
    return *a == *b;
}

static void c_strcpy_n(char* dst, const char* src, uint32_t max_len) {
    uint32_t i = 0;
    if (!dst || max_len == 0) return;
    while (src && src[i] && i + 1U < max_len) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void macros_reset(void) {
    g_macro_cnt = 0;
}

static void macro_add(const char* name, const char* val) {
    for (uint32_t i = 0; i < g_macro_cnt; i++) {
        if (c_streq(g_macros[i].name, name)) {
            c_strcpy_n(g_macros[i].val, val, 128U);
            return;
        }
    }
    if (g_macro_cnt + 1U > g_macro_cap) {
        uint32_t ncap = (g_macro_cap == 0) ? 32U : (g_macro_cap * 2U);
        cc_macro_t* nb = (cc_macro_t*)malloc(ncap * (uint32_t)sizeof(cc_macro_t));
        if (!nb) return;
        for (uint32_t i = 0; i < g_macro_cnt; i++) nb[i] = g_macros[i];
        if (g_macros) free(g_macros);
        g_macros = nb;
        g_macro_cap = ncap;
    }
    c_strcpy_n(g_macros[g_macro_cnt].name, name, 64U);
    c_strcpy_n(g_macros[g_macro_cnt].val, val, 128U);
    g_macro_cnt++;
}

static const cc_macro_t* macro_find(const char* name) {
    for (uint32_t i = 0; i < g_macro_cnt; i++) {
        if (c_streq(g_macros[i].name, name)) return &g_macros[i];
    }
    return NULL;
}

static bool tok_push(cc_tok_list_t* list, cc_tok_kind_t kind, const char* text, int64_t num_val, uint32_t line) {
    if (list->count + 1U > list->cap) {
        uint32_t ncap = (list->cap == 0) ? 256U : (list->cap * 2U);
        cc_token_t* nb = (cc_token_t*)malloc(ncap * (uint32_t)sizeof(cc_token_t));
        if (!nb) return false;
        for (uint32_t i = 0; i < list->count; i++) nb[i] = list->items[i];
        if (list->items) free(list->items);
        list->items = nb;
        list->cap = ncap;
    }
    cc_token_t* t = &list->items[list->count++];
    t->kind = kind;
    t->num_val = num_val;
    t->line = line;
    c_strcpy_n(t->text, text ? text : "", 128U);
    return true;
}

void cc_tok_list_free(cc_tok_list_t* list) {
    if (list && list->items) free(list->items);
    if (list) {
        list->items = NULL;
        list->count = 0;
        list->cap = 0;
        list->pos = 0;
    }
}

static cc_tok_kind_t lookup_keyword(const char* s) {
    if (c_streq(s, "int") || c_streq(s, "int32_t") || c_streq(s, "uint32_t") || c_streq(s, "short") || c_streq(s, "uint16_t")) return TOK_INT;
    if (c_streq(s, "long") || c_streq(s, "int64_t") || c_streq(s, "uint64_t") || c_streq(s, "size_t") || c_streq(s, "uintptr_t")) return TOK_LONG;
    if (c_streq(s, "char") || c_streq(s, "uint8_t") || c_streq(s, "int8_t") || c_streq(s, "bool") || c_streq(s, "_Bool")) return TOK_CHAR_KW;
    if (c_streq(s, "void")) return TOK_VOID;
    if (c_streq(s, "return")) return TOK_RETURN;
    if (c_streq(s, "if")) return TOK_IF;
    if (c_streq(s, "else")) return TOK_ELSE;
    if (c_streq(s, "while")) return TOK_WHILE;
    if (c_streq(s, "for")) return TOK_FOR;
    if (c_streq(s, "break")) return TOK_BREAK;
    if (c_streq(s, "continue")) return TOK_CONTINUE;
    if (c_streq(s, "sizeof")) return TOK_SIZEOF;
    if (c_streq(s, "extern")) return TOK_EXTERN;
    if (c_streq(s, "static")) return TOK_STATIC;
    if (c_streq(s, "const")) return TOK_CONST;
    if (c_streq(s, "struct")) return TOK_STRUCT;
    if (c_streq(s, "typedef")) return TOK_TYPEDEF;
    return TOK_IDENT;
}

static bool is_alpha_c(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static bool is_digit_c(char c) {
    return (c >= '0' && c <= '9');
}

static void lex_buffer(const char* src, uint32_t src_len, int depth, cc_log_fn log_cb, cc_tok_list_t* out_list, uint32_t* out_lines) {
    if (depth > 8 || !src) return;
    uint32_t i = 0;
    uint32_t line = 1;

    while (i < src_len) {
        char c = src[i];

        if (c == '\n') {
            line++;
            i++;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\r') {
            i++;
            continue;
        }
        if (c == '/' && i + 1U < src_len && src[i + 1U] == '/') {
            while (i < src_len && src[i] != '\n') i++;
            continue;
        }
        if (c == '/' && i + 1U < src_len && src[i + 1U] == '*') {
            i += 2U;
            while (i + 1U < src_len && !(src[i] == '*' && src[i + 1U] == '/')) {
                if (src[i] == '\n') line++;
                i++;
            }
            if (i + 1U < src_len) i += 2U;
            continue;
        }
        if (c == '#') {
            i++;
            while (i < src_len && (src[i] == ' ' || src[i] == '\t')) i++;
            char dir[31 + 1];
            uint32_t di = 0;
            while (i < src_len && is_alpha_c(src[i]) && di < 31U) dir[di++] = src[i++];
            dir[di] = '\0';
            while (i < src_len && (src[i] == ' ' || src[i] == '\t')) i++;

            if (c_streq(dir, "define")) {
                char mname[63 + 1];
                uint32_t mi = 0;
                while (i < src_len && (is_alpha_c(src[i]) || is_digit_c(src[i])) && mi < 63U) {
                    mname[mi++] = src[i++];
                }
                mname[mi] = '\0';
                while (i < src_len && (src[i] == ' ' || src[i] == '\t')) i++;
                char mval[127 + 1];
                uint32_t vi = 0;
                while (i < src_len && src[i] != '\n' && src[i] != '\r' && vi < 127U) {
                    if (src[i] == '/' && i + 1U < src_len && src[i + 1U] == '/') break;
                    mval[vi++] = src[i++];
                }
                while (vi > 0 && (mval[vi - 1U] == ' ' || mval[vi - 1U] == '\t')) vi--;
                mval[vi] = '\0';
                if (mi > 0) macro_add(mname, mval);
            } else if (c_streq(dir, "include")) {
                char end_ch = '"';
                if (i < src_len && src[i] == '<') { end_ch = '>'; i++; }
                else if (i < src_len && src[i] == '"') { end_ch = '"'; i++; }
                char inc_name[127 + 1];
                uint32_t ii = 0;
                while (i < src_len && src[i] != end_ch && src[i] != '\n' && ii < 127U) {
                    inc_name[ii++] = src[i++];
                }
                inc_name[ii] = '\0';

                bool is_builtin_hdr =
                    c_streq(inc_name, "stdio.h") || c_streq(inc_name, "stdlib.h") ||
                    c_streq(inc_name, "string.h") || c_streq(inc_name, "stdint.h") ||
                    c_streq(inc_name, "stddef.h") || c_streq(inc_name, "stdbool.h") ||
                    c_streq(inc_name, "ctype.h") || c_streq(inc_name, "stdarg.h");
                if (!is_builtin_hdr && ii > 0) {
                    int32_t fsz = ufs_file_size(inc_name);
                    if (fsz > 0) {
                        uint8_t* fbuf = (uint8_t*)malloc((uint32_t)fsz + 2U);
                        if (fbuf) {
                            int32_t rd = ufs_read_file(inc_name, fbuf, (uint32_t)fsz);
                            if (rd > 0) {
                                fbuf[rd] = '\0';
                                lex_buffer((const char*)fbuf, (uint32_t)rd, depth + 1, log_cb, out_list, NULL);
                            }
                            free(fbuf);
                        }
                    }
                }
            }
            while (i < src_len && src[i] != '\n') i++;
            continue;
        }
        if (c == '"') {
            i++;
            char sbuf[127 + 1];
            uint32_t si = 0;
            while (i < src_len && src[i] != '"' && src[i] != '\n') {
                char ch = src[i++];
                if (ch == '\\' && i < src_len) {
                    char esc = src[i++];
                    if (esc == 'n') ch = '\n';
                    else if (esc == 'r') ch = '\r';
                    else if (esc == 't') ch = '\t';
                    else if (esc == '0') ch = '\0';
                    else ch = esc;
                }
                if (si + 1U < sizeof(sbuf)) sbuf[si++] = ch;
            }
            sbuf[si] = '\0';
            if (i < src_len && src[i] == '"') i++;
            tok_push(out_list, TOK_STR, sbuf, (int64_t)si, line);
            continue;
        }
        if (c == '\'') {
            i++;
            int64_t ch = 0;
            if (i < src_len) {
                if (src[i] == '\\' && i + 1U < src_len) {
                    i++;
                    char esc = src[i++];
                    if (esc == 'n') ch = 10;
                    else if (esc == 'r') ch = 13;
                    else if (esc == 't') ch = 9;
                    else if (esc == '0') ch = 0;
                    else ch = (unsigned char)esc;
                } else {
                    ch = (unsigned char)src[i++];
                }
            }
            if (i < src_len && src[i] == '\'') i++;
            tok_push(out_list, TOK_NUM, "", ch, line);
            continue;
        }
        if (is_digit_c(c)) {
            int64_t val = 0;
            if (c == '0' && i + 1U < src_len && (src[i + 1U] == 'x' || src[i + 1U] == 'X')) {
                i += 2U;
                while (i < src_len) {
                    char h = src[i];
                    if (h >= '0' && h <= '9') val = (val << 4) | (h - '0');
                    else if (h >= 'a' && h <= 'f') val = (val << 4) | (h - 'a' + 10);
else if (h >= 'A' && h <= 'F') val = (val << 4) | (h - 'A' + 10);
else break;
i++;
}
} else {
while (i < src_len && is_digit_c(src[i])) {
val = val * 10 + (src[i] - '0');
i++;
}
}
while (i < src_len && (src[i] == 'u' || src[i] == 'U' || src[i] == 'l' || src[i] == 'L')) i++;
tok_push(out_list, TOK_NUM, "", val, line);
continue;
}
if (is_alpha_c(c)) {
char ibuf[127 + 1];
uint32_t ii = 0;
while (i < src_len && (is_alpha_c(src[i]) || is_digit_c(src[i])) && ii < 127U) {
ibuf[ii++] = src[i++];
}
ibuf[ii] = '\0';
const cc_macro_t* m = macro_find(ibuf);
if (m && m->val[0] != '\0') {
lex_buffer(m->val, c_strlen(m->val), depth + 1, log_cb, out_list, NULL);
continue;
}
cc_tok_kind_t kw = lookup_keyword(ibuf);
tok_push(out_list, kw, ibuf, 0, line);
continue;
}
char n1 = (i + 1U < src_len) ? src[i + 1U] : '\0';
if (c == '=' && n1 == '=') { tok_push(out_list, TOK_EQ, "==", 0, line); i += 2U; continue; }
if (c == '!' && n1 == '=') { tok_push(out_list, TOK_NEQ, "!=", 0, line); i += 2U; continue; }
if (c == '<' && n1 == '=') { tok_push(out_list, TOK_LE, "<=", 0, line); i += 2U; continue; }
if (c == '>' && n1 == '=') { tok_push(out_list, TOK_GE, ">=", 0, line); i += 2U; continue; }
if (c == '&' && n1 == '&') { tok_push(out_list, TOK_ANDAND, "&&", 0, line); i += 2U; continue; }
if (c == '|' && n1 == '|') { tok_push(out_list, TOK_OROR, "||", 0, line); i += 2U; continue; }
if (c == '+' && n1 == '+') { tok_push(out_list, TOK_INC, "++", 0, line); i += 2U; continue; }
if (c == '-' && n1 == '-') { tok_push(out_list, TOK_DEC, "--", 0, line); i += 2U; continue; }
if (c == '+' && n1 == '=') { tok_push(out_list, TOK_PLUSEQ, "+=", 0, line); i += 2U; continue; }
if (c == '-' && n1 == '=') { tok_push(out_list, TOK_MINUSEQ, "-=", 0, line); i += 2U; continue; }
if (c == '-' && n1 == '>') { tok_push(out_list, TOK_ARROW, "->", 0, line); i += 2U; continue; }
cc_tok_kind_t single = TOK_EOF;
switch (c) {
case '(': single = TOK_LPAREN; break;
case ')': single = TOK_RPAREN; break;
case '{': single = TOK_LBRACE; break;
case '}': single = TOK_RBRACE; break;
case '[': single = TOK_LBRACKET; break;
case ']': single = TOK_RBRACKET; break;
case ';': single = TOK_SEMI; break;
case ',': single = TOK_COMMA; break;
case '=': single = TOK_ASSIGN; break;
case '+': single = TOK_PLUS; break;
case '-': single = TOK_MINUS; break;
case '*': single = TOK_STAR; break;
case '/': single = TOK_SLASH; break;
case '%': single = TOK_PERCENT; break;
case '<': single = TOK_LT; break;
case '>': single = TOK_GT; break;
case '!': single = TOK_NOT; break;
case '&': single = TOK_AMP; break;
case '|': single = TOK_PIPE; break;
case '.': single = TOK_DOT; break;
case ':': single = TOK_COLON; break;
case '?': single = TOK_QMARK; break;
default: break;
}
if (single != TOK_EOF) {
char one[1 + 1] = { c, '\0' };
tok_push(out_list, single, one, 0, line);
}
i++;
}
if (out_lines) *out_lines = line;
}
bool cc_preprocess_and_lex(const char* src, uint32_t src_len, cc_log_fn log_cb, cc_tok_list_t* out_list, uint32_t* out_lines) {
if (!src || !out_list) return false;
out_list->items = NULL;
out_list->count = 0;
out_list->cap = 0;
out_list->pos = 0;
macros_reset();
macro_add("NULL", "0");
macro_add("true", "1");
macro_add("false", "0");
macro_add("EOF", "-1");
lex_buffer(src, src_len, 0, log_cb, out_list, out_lines);
return tok_push(out_list, TOK_EOF, "", 0, out_lines ? *out_lines : 1U);
}
