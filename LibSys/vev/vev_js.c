/* =======================================================================
 * FILE: LibSys/vev/vev_js.c
 * DESCRIPTION: Innebygd JavaScript-motor for Vev (/LibSys/VEV_JS.ELF).
 * ======================================================================= */
#include "vev_engine.h"
#include "vev_mem.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

static vev_host_services_t* g_host = NULL;
static vev_html_api_t*      g_dom  = NULL;

enum {
    JS_MAX_VARS       = 64U,
    JS_MAX_FUNCS      = 24U,
    JS_MAX_NAME_LEN   = 32U,
    JS_MAX_STR_LEN    = 256U,
    JS_MAX_PARAMS     = 6U,
    JS_CONSOLE_CAP    = 1024U,
    JS_MAX_LOOP_STEPS = 4096U
};

typedef enum {
    JS_VAL_UNDEF = 0,
    JS_VAL_NUM,
    JS_VAL_STR,
    JS_VAL_BOOL
} js_val_type_t;

typedef struct {
    js_val_type_t type;
    int64_t       num;
    char          str[JS_MAX_STR_LEN];
} js_val_t;

typedef struct {
    char     name[JS_MAX_NAME_LEN];
    js_val_t val;
    bool     used;
} js_var_t;

typedef struct {
    char        name[JS_MAX_NAME_LEN];
    char        params[JS_MAX_PARAMS][JS_MAX_NAME_LEN];
    uint32_t    param_count;
    const char* body_start;
    uint32_t    body_len;
    bool        used;
} js_func_t;

typedef struct {
    const char* src;
    uint32_t    len;
    uint32_t    pos;
    bool        has_return;
    js_val_t    ret_val;
} js_parser_t;

static js_var_t  g_vars[JS_MAX_VARS];
static js_func_t g_funcs[JS_MAX_FUNCS];
static char      g_last_alert[JS_MAX_STR_LEN];
static char      g_console_buf[JS_CONSOLE_CAP];
static uint32_t  g_console_len = 0U;

static bool js_is_alpha(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$';
}
static bool js_is_digit(char c) { return (c >= '0' && c <= '9'); }
static bool js_is_alnum(char c) { return js_is_alpha(c) || js_is_digit(c); }
static bool js_is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

static bool js_streq(const char* a, const char* b) {
    uint32_t i = 0U;
    while (a[i] != '\0' && b[i] != '\0') {
        if (a[i] != b[i]) return false;
        i++;
    }
    return a[i] == b[i];
}

static void js_strcpy(char* dst, const char* src, uint32_t cap) {
    if (!dst || cap == 0U) return;
    uint32_t i = 0U;
    if (src) {
        while (src[i] != '\0' && (i + 1U) < cap) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static void js_strcat(char* dst, const char* src, uint32_t cap) {
    uint32_t d = 0U;
    while (dst[d] != '\0') d++;
    uint32_t i = 0U;
    while (src[i] != '\0' && (d + i + 1U) < cap) {
        dst[d + i] = src[i];
        i++;
    }
    dst[d + i] = '\0';
}

static void js_int_to_str(int64_t v, char* out, uint32_t cap) {
    if (cap == 0U) return;
    if (v == 0) { js_strcpy(out, "0", cap); return; }
    char tmp[32];
    uint32_t p = 0U;
    bool neg = false;
    uint64_t u = 0ULL;
    if (v < 0) { neg = true; u = (uint64_t)(-v); }
    else { u = (uint64_t)v; }
    while (u > 0ULL && p < 30U) {
        tmp[p++] = (char)('0' + (u % 10ULL));
        u /= 10ULL;
    }
    uint32_t k = 0U;
    if (neg && (k + 1U) < cap) out[k++] = '-';
    while (p > 0U && (k + 1U) < cap) out[k++] = tmp[--p];
    out[k] = '\0';
}

static void js_val_to_str(const js_val_t* v, char* out, uint32_t cap) {
    if (!v) { js_strcpy(out, "undefined", cap); return; }
    if (v->type == JS_VAL_STR) js_strcpy(out, v->str, cap);
    else if (v->type == JS_VAL_NUM) js_int_to_str(v->num, out, cap);
    else if (v->type == JS_VAL_BOOL) js_strcpy(out, v->num ? "true" : "false", cap);
    else js_strcpy(out, "undefined", cap);
}

static bool js_val_truthy(const js_val_t* v) {
    if (!v || v->type == JS_VAL_UNDEF) return false;
    if (v->type == JS_VAL_NUM || v->type == JS_VAL_BOOL) return v->num != 0;
    return v->str[0] != '\0';
}

static js_val_t* js_get_var(const char* name) {
    for (uint32_t i = 0U; i < JS_MAX_VARS; i++) {
        if (g_vars[i].used && js_streq(g_vars[i].name, name)) return &g_vars[i].val;
    }
    return NULL;
}

static void js_set_var(const char* name, js_val_t val) {
    js_val_t* existing = js_get_var(name);
    if (existing) { *existing = val; return; }
    for (uint32_t i = 0U; i < JS_MAX_VARS; i++) {
        if (!g_vars[i].used) {
            g_vars[i].used = true;
            js_strcpy(g_vars[i].name, name, JS_MAX_NAME_LEN);
            g_vars[i].val = val;
            return;
        }
    }
}

static void js_console_append(const char* msg) {
    if (!msg) return;
    uint32_t i = 0U;
    while (msg[i] != '\0' && (g_console_len + 2U) < JS_CONSOLE_CAP) {
        g_console_buf[g_console_len++] = msg[i++];
    }
    if ((g_console_len + 1U) < JS_CONSOLE_CAP) {
        g_console_buf[g_console_len++] = '\n';
    }
    g_console_buf[g_console_len] = '\0';
}

static void skip_ws(js_parser_t* p) {
    while (p->pos < p->len) {
        char c = p->src[p->pos];
        if (js_is_space(c)) { p->pos++; continue; }
        if (c == '/' && (p->pos + 1U) < p->len && p->src[p->pos + 1U] == '/') {
            while (p->pos < p->len && p->src[p->pos] != '\n') p->pos++;
            continue;
        }
        if (c == '/' && (p->pos + 1U) < p->len && p->src[p->pos + 1U] == '*') {
            p->pos += 2U;
            while ((p->pos + 1U) < p->len && !(p->src[p->pos] == '*' && p->src[p->pos + 1U] == '/')) p->pos++;
            if ((p->pos + 1U) < p->len) p->pos += 2U;
            continue;
        }
        break;
    }
}

static bool match_kw(js_parser_t* p, const char* kw) {
    skip_ws(p);
    uint32_t klen = 0U;
    while (kw[klen] != '\0') klen++;
    if (p->pos + klen > p->len) return false;
    for (uint32_t i = 0U; i < klen; i++) {
        if (p->src[p->pos + i] != kw[i]) return false;
    }
    if (p->pos + klen < p->len && js_is_alnum(p->src[p->pos + klen])) return false;
    p->pos += klen;
    return true;
}

static void parse_ident(js_parser_t* p, char* out, uint32_t cap) {
    skip_ws(p);
    uint32_t k = 0U;
    while (p->pos < p->len && js_is_alnum(p->src[p->pos])) {
        if ((k + 1U) < cap) out[k++] = p->src[p->pos];
        p->pos++;
    }
    out[k] = '\0';
}

static js_val_t eval_expr(js_parser_t* p);
static void exec_stmt(js_parser_t* p);

static js_val_t call_function(const char* fname, js_val_t* args, uint32_t argc) {
    js_val_t undef = { JS_VAL_UNDEF, 0, "" };

    if (js_streq(fname, "alert") && argc >= 1U) {
        js_val_to_str(args, g_last_alert, sizeof(g_last_alert));
        js_console_append(g_last_alert);
        return undef;
    }

    for (uint32_t i = 0U; i < JS_MAX_FUNCS; i++) {
        js_func_t* fn = &g_funcs[i];
        if (fn->used && js_streq(fn->name, fname)) {
            for (uint32_t a = 0U; a < fn->param_count; a++) {
                js_val_t pv = (a < argc) ? args[a] : undef;
                js_set_var(fn->params[a], pv);
            }
            js_parser_t sub_p = { fn->body_start, fn->body_len, 0U, false, undef };
            while (sub_p.pos < sub_p.len && !sub_p.has_return) {
                skip_ws(&sub_p);
                if (sub_p.pos >= sub_p.len) break;
                exec_stmt(&sub_p);
            }
            return sub_p.ret_val;
        }
    }
    return undef;
}

static js_val_t eval_primary(js_parser_t* p) {
    skip_ws(p);
    js_val_t res = { JS_VAL_UNDEF, 0, "" };
    if (p->pos >= p->len) return res;

    char c = p->src[p->pos];
    if (c == '(') {
        p->pos++;
        res = eval_expr(p);
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ')') p->pos++;
        return res;
    }
    if (c == '!') {
        p->pos++;
        js_val_t inner = eval_primary(p);
        res.type = JS_VAL_BOOL;
        res.num  = js_val_truthy(&inner) ? 0 : 1;
        return res;
    }
    if (c == '-') {
        p->pos++;
        js_val_t inner = eval_primary(p);
        res.type = JS_VAL_NUM;
        res.num  = -inner.num;
        return res;
    }
    if (c == '"' || c == '\'') {
        char quote = c;
        p->pos++;
        uint32_t k = 0U;
        while (p->pos < p->len && p->src[p->pos] != quote) {
            char sc = p->src[p->pos++];
            if (sc == '\\' && p->pos < p->len) {
                char esc = p->src[p->pos++];
                if (esc == 'n') sc = '\n';
                else if (esc == 't') sc = '\t';
                else sc = esc;
            }
            if ((k + 1U) < JS_MAX_STR_LEN) res.str[k++] = sc;
        }
        if (p->pos < p->len && p->src[p->pos] == quote) p->pos++;
        res.str[k] = '\0';
        res.type = JS_VAL_STR;
        return res;
    }
    if (js_is_digit(c)) {
        int64_t val = 0;
        while (p->pos < p->len && js_is_digit(p->src[p->pos])) {
            val = (val * 10) + (int64_t)(p->src[p->pos++] - '0');
        }
        res.type = JS_VAL_NUM;
        res.num  = val;
        return res;
    }
    if (js_is_alpha(c)) {
        char ident[JS_MAX_NAME_LEN];
        parse_ident(p, ident, sizeof(ident));
        if (js_streq(ident, "true"))  { res.type = JS_VAL_BOOL; res.num = 1; return res; }
        if (js_streq(ident, "false")) { res.type = JS_VAL_BOOL; res.num = 0; return res; }

        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == '.') {
            p->pos++;
            char prop[JS_MAX_NAME_LEN];
            parse_ident(p, prop, sizeof(prop));
            skip_ws(p);
            if (js_streq(ident, "document") && js_streq(prop, "title")) {
                res.type = JS_VAL_STR;
                if (g_dom && g_dom->get_title) js_strcpy(res.str, g_dom->get_title(), sizeof(res.str));
                return res;
            }
            if (p->pos < p->len && p->src[p->pos] == '(') {
                p->pos++;
                js_val_t args[JS_MAX_PARAMS];
                uint32_t argc = 0U;
                while (p->pos < p->len) {
                    skip_ws(p);
                    if (p->src[p->pos] == ')') { p->pos++; break; }
                    if (argc < JS_MAX_PARAMS) args[argc++] = eval_expr(p);
                    else (void)eval_expr(p);
                    skip_ws(p);
                    if (p->pos < p->len && p->src[p->pos] == ',') p->pos++;
                }
                if (js_streq(ident, "console") && js_streq(prop, "log") && argc >= 1U) {
                    char msg[JS_MAX_STR_LEN];
                    js_val_to_str(&args[0], msg, sizeof(msg));
                    js_console_append(msg);
                } else if (js_streq(ident, "document") && js_streq(prop, "write") && argc >= 1U) {
                    char msg[JS_MAX_STR_LEN];
                    js_val_to_str(&args[0], msg, sizeof(msg));
                    if (g_dom && g_dom->append_text) g_dom->append_text(msg);
                }
                return res;
            }
        }

        if (p->pos < p->len && p->src[p->pos] == '(') {
            p->pos++;
            js_val_t args[JS_MAX_PARAMS];
            uint32_t argc = 0U;
            while (p->pos < p->len) {
                skip_ws(p);
                if (p->src[p->pos] == ')') { p->pos++; break; }
                if (argc < JS_MAX_PARAMS) args[argc++] = eval_expr(p);
                else (void)eval_expr(p);
                skip_ws(p);
                if (p->pos < p->len && p->src[p->pos] == ',') p->pos++;
            }
            return call_function(ident, args, argc);
        }

        js_val_t* v = js_get_var(ident);
        if (v) return *v;
    }
    return res;
}

static js_val_t eval_mul(js_parser_t* p) {
    js_val_t left = eval_primary(p);
    while (true) {
        skip_ws(p);
        if (p->pos >= p->len) break;
        char op = p->src[p->pos];
        if (op != '*' && op != '/' && op != '%') break;
        p->pos++;
        js_val_t right = eval_primary(p);
        left.type = JS_VAL_NUM;
        if (op == '*') left.num = left.num * right.num;
        else if (op == '/' && right.num != 0) left.num = left.num / right.num;
        else if (op == '%' && right.num != 0) left.num = left.num % right.num;
    }
    return left;
}

static js_val_t eval_add(js_parser_t* p) {
    js_val_t left = eval_mul(p);
    while (true) {
        skip_ws(p);
        if (p->pos >= p->len) break;
        char op = p->src[p->pos];
        if (op != '+' && op != '-') break;
        p->pos++;
        js_val_t right = eval_mul(p);
        if (op == '+' && (left.type == JS_VAL_STR || right.type == JS_VAL_STR)) {
            char s1[JS_MAX_STR_LEN], s2[JS_MAX_STR_LEN];
            js_val_to_str(&left, s1, sizeof(s1));
            js_val_to_str(&right, s2, sizeof(s2));
            js_strcat(s1, s2, sizeof(s1));
            left.type = JS_VAL_STR;
            js_strcpy(left.str, s1, sizeof(left.str));
        } else {
            left.type = JS_VAL_NUM;
            left.num = (op == '+') ? (left.num + right.num) : (left.num - right.num);
        }
    }
    return left;
}

static js_val_t eval_cmp(js_parser_t* p) {
    js_val_t left = eval_add(p);
    skip_ws(p);
    if (p->pos + 1U < p->len) {
        char c1 = p->src[p->pos];
        char c2 = p->src[p->pos + 1U];
        if ((c1 == '=' && c2 == '=') || (c1 == '!' && c2 == '=')) {
            bool eq = (c1 == '=');
            p->pos += 2U;
            if (p->pos < p->len && p->src[p->pos] == '=') p->pos++;
            js_val_t right = eval_add(p);
            bool same = false;
            if (left.type == JS_VAL_STR || right.type == JS_VAL_STR) {
                char s1[JS_MAX_STR_LEN], s2[JS_MAX_STR_LEN];
                js_val_to_str(&left, s1, sizeof(s1));
                js_val_to_str(&right, s2, sizeof(s2));
                same = js_streq(s1, s2);
            } else {
                same = (left.num == right.num);
            }
            js_val_t b = { JS_VAL_BOOL, (eq ? same : !same) ? 1 : 0, "" };
            return b;
        }
        if (c1 == '<' || c1 == '>') {
            p->pos++;
            bool ge = false;
            if (p->pos < p->len && p->src[p->pos] == '=') { ge = true; p->pos++; }
            js_val_t right = eval_add(p);
            bool ok = (c1 == '<') ? (ge ? (left.num <= right.num) : (left.num < right.num))
                                  : (ge ? (left.num >= right.num) : (left.num > right.num));
            js_val_t b = { JS_VAL_BOOL, ok ? 1 : 0, "" };
            return b;
        }
    }
    return left;
}

static js_val_t eval_expr(js_parser_t* p) {
    js_val_t left = eval_cmp(p);
    while (p->pos + 1U < p->len) {
        skip_ws(p);
        char c1 = p->src[p->pos];
        char c2 = p->src[p->pos + 1U];
        if ((c1 == '&' && c2 == '&') || (c1 == '|' && c2 == '|')) {
            p->pos += 2U;
            js_val_t right = eval_cmp(p);
            bool ok = (c1 == '&') ? (js_val_truthy(&left) && js_val_truthy(&right))
: (js_val_truthy(&left) || js_val_truthy(&right));
left.type = JS_VAL_BOOL;
left.num  = ok ? 1 : 0;
} else {
break;
}
}
return left;
}

static void extract_block(js_parser_t* p, const char** out_start, uint32_t* out_len) {
    skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == '{') {
        p->pos++;
        uint32_t start = p->pos;
        uint32_t depth = 1U;
        while (p->pos < p->len && depth > 0U) {
            char c = p->src[p->pos];
            if (c == '{') depth++;
            else if (c == '}') depth--;
            if (depth > 0U) p->pos++;
        }
        *out_start = p->src + start;
        *out_len   = p->pos - start;
        if (p->pos < p->len && p->src[p->pos] == '}') p->pos++;
    } else {
        uint32_t start = p->pos;
        while (p->pos < p->len && p->src[p->pos] != ';') p->pos++;
        *out_start = p->src + start;
        *out_len   = p->pos - start;
        if (p->pos < p->len && p->src[p->pos] == ';') p->pos++;
    }
}

static void exec_block_str(const char* start, uint32_t len, js_parser_t* parent) {
    js_parser_t blk = { start, len, 0U, false, { JS_VAL_UNDEF, 0, "" } };
    while (blk.pos < blk.len && !blk.has_return) {
        skip_ws(&blk);
        if (blk.pos >= blk.len) break;
        exec_stmt(&blk);
    }
    if (blk.has_return && parent) {
        parent->has_return = true;
        parent->ret_val    = blk.ret_val;
    }
}

static void exec_stmt(js_parser_t* p) {
    skip_ws(p);
    if (p->pos >= p->len) return;
    if (p->src[p->pos] == ';') { p->pos++; return; }

    if (match_kw(p, "var") || match_kw(p, "let") || match_kw(p, "const")) {
        char name[JS_MAX_NAME_LEN];
        parse_ident(p, name, sizeof(name));
        skip_ws(p);
        js_val_t val = { JS_VAL_UNDEF, 0, "" };
        if (p->pos < p->len && p->src[p->pos] == '=') {
            p->pos++;
            val = eval_expr(p);
        }
        js_set_var(name, val);
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ';') p->pos++;
        return;
    }

    if (match_kw(p, "function")) {
        char fname[JS_MAX_NAME_LEN];
        parse_ident(p, fname, sizeof(fname));
        skip_ws(p);
        js_func_t* slot = NULL;
        for (uint32_t i = 0U; i < JS_MAX_FUNCS; i++) {
            if (!g_funcs[i].used) { slot = &g_funcs[i]; break; }
        }
        if (slot) {
            slot->used = true;
            js_strcpy(slot->name, fname, JS_MAX_NAME_LEN);
            slot->param_count = 0U;
        }
        if (p->pos < p->len && p->src[p->pos] == '(') {
            p->pos++;
            while (p->pos < p->len && p->src[p->pos] != ')') {
                char param[JS_MAX_NAME_LEN];
                parse_ident(p, param, sizeof(param));
                if (slot && param[0] != '\0' && slot->param_count < JS_MAX_PARAMS) {
                    js_strcpy(slot->params[slot->param_count++], param, JS_MAX_NAME_LEN);
                }
                skip_ws(p);
                if (p->pos < p->len && p->src[p->pos] == ',') p->pos++;
            }
            if (p->pos < p->len && p->src[p->pos] == ')') p->pos++;
        }
        const char* bstart = NULL;
        uint32_t blen = 0U;
        extract_block(p, &bstart, &blen);
        if (slot) { slot->body_start = bstart; slot->body_len = blen; }
        return;
    }

    if (match_kw(p, "return")) {
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] != ';') {
            p->ret_val = eval_expr(p);
        }
        p->has_return = true;
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ';') p->pos++;
        return;
    }

    if (match_kw(p, "if")) {
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == '(') p->pos++;
        js_val_t cond = eval_expr(p);
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ')') p->pos++;

        const char* then_s = NULL; uint32_t then_l = 0U;
        extract_block(p, &then_s, &then_l);

        const char* else_s = NULL; uint32_t else_l = 0U;
        if (match_kw(p, "else")) {
            extract_block(p, &else_s, &else_l);
        }

        if (js_val_truthy(&cond)) exec_block_str(then_s, then_l, p);
        else if (else_s) exec_block_str(else_s, else_l, p);
        return;
    }

    if (match_kw(p, "while")) {
        skip_ws(p);
        uint32_t cond_pos = p->pos;
        if (p->pos < p->len && p->src[p->pos] == '(') p->pos++;
        (void)eval_expr(p);
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ')') p->pos++;
        const char* body_s = NULL; uint32_t body_l = 0U;
        extract_block(p, &body_s, &body_l);

        uint32_t guard = 0U;
        while (guard++ < JS_MAX_LOOP_STEPS && !p->has_return) {
            js_parser_t cp = { p->src, p->len, cond_pos, false, { JS_VAL_UNDEF, 0, "" } };
            if (cp.pos < cp.len && cp.src[cp.pos] == '(') cp.pos++;
            js_val_t cv = eval_expr(&cp);
            if (!js_val_truthy(&cv)) break;
            exec_block_str(body_s, body_l, p);
        }
        return;
    }

    if (match_kw(p, "for")) {
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == '(') p->pos++;
        exec_stmt(p);
        uint32_t cond_pos = p->pos;
        while (p->pos < p->len && p->src[p->pos] != ';') p->pos++;
        if (p->pos < p->len) p->pos++;
        uint32_t step_pos = p->pos;
        while (p->pos < p->len && p->src[p->pos] != ')') p->pos++;
        uint32_t step_end = p->pos;
        if (p->pos < p->len) p->pos++;
        const char* body_s = NULL; uint32_t body_l = 0U;
        extract_block(p, &body_s, &body_l);

        uint32_t guard = 0U;
        while (guard++ < JS_MAX_LOOP_STEPS && !p->has_return) {
            js_parser_t cp = { p->src, step_pos, cond_pos, false, { JS_VAL_UNDEF, 0, "" } };
            js_val_t cv = eval_expr(&cp);
            if (!js_val_truthy(&cv)) break;
            exec_block_str(body_s, body_l, p);
            if (p->has_return) break;
            exec_block_str(p->src + step_pos, step_end - step_pos, NULL);
        }
        return;
    }

    uint32_t save_pos = p->pos;
    char lhs[JS_MAX_NAME_LEN];
    parse_ident(p, lhs, sizeof(lhs));
    skip_ws(p);

    if (lhs[0] != '\0' && p->pos < p->len && p->src[p->pos] == '=') {
        p->pos++;
        js_val_t val = eval_expr(p);
        js_set_var(lhs, val);
        skip_ws(p);
        if (p->pos < p->len && p->src[p->pos] == ';') p->pos++;
        return;
    }

    if (js_streq(lhs, "document") && p->pos < p->len && p->src[p->pos] == '.') {
        p->pos++;
        char prop[JS_MAX_NAME_LEN];
        parse_ident(p, prop, sizeof(prop));
        skip_ws(p);
        if (js_streq(prop, "title") && p->pos < p->len && p->src[p->pos] == '=') {
            p->pos++;
            js_val_t v = eval_expr(p);
            char tbuf[VEV_ENG_MAX_TITLE_LEN];
            js_val_to_str(&v, tbuf, sizeof(tbuf));
            if (g_dom && g_dom->set_title) g_dom->set_title(tbuf);
            skip_ws(p);
            if (p->pos < p->len && p->src[p->pos] == ';') p->pos++;
            return;
        }
        if (js_streq(prop, "getElementById") && p->pos < p->len && p->src[p->pos] == '(') {
            p->pos++;
            js_val_t id_val = eval_expr(p);
            skip_ws(p);
            if (p->pos < p->len && p->src[p->pos] == ')') p->pos++;
            skip_ws(p);
            if (p->pos < p->len && p->src[p->pos] == '.') {
                p->pos++;
                char subprop[JS_MAX_NAME_LEN];
                parse_ident(p, subprop, sizeof(subprop));
                skip_ws(p);
                if ((js_streq(subprop, "innerHTML") || js_streq(subprop, "innerText")) &&
                    p->pos < p->len && p->src[p->pos] == '=') {
                    p->pos++;
                    js_val_t rhs = eval_expr(p);
                    char id_str[JS_MAX_NAME_LEN], txt_str[JS_MAX_STR_LEN];
                    js_val_to_str(&id_val, id_str, sizeof(id_str));
                    js_val_to_str(&rhs, txt_str, sizeof(txt_str));
                    if (g_dom && g_dom->set_element_text) {
                        g_dom->set_element_text(id_str, txt_str);
                    }
                    skip_ws(p);
                    if (p->pos < p->len && p->src[p->pos] == ';') p->pos++;
                    return;
                }
            }
        }
    }

    p->pos = save_pos;
    (void)eval_expr(p);
    skip_ws(p);
    if (p->pos < p->len && p->src[p->pos] == ';') p->pos++;
}

static void js_reset_ctx(void) {
    for (uint32_t i = 0U; i < JS_MAX_VARS; i++) g_vars[i].used = false;
    for (uint32_t i = 0U; i < JS_MAX_FUNCS; i++) g_funcs[i].used = false;
    g_last_alert[0] = '\0';
    g_console_buf[0] = '\0';
    g_console_len = 0U;
}

static bool js_eval_code(const char* code, uint32_t code_len, vev_html_api_t* dom_api) {
    if (!code || code_len == 0U) return false;
    g_dom = dom_api;
    js_parser_t p = { code, code_len, 0U, false, { JS_VAL_UNDEF, 0, "" } };
    uint32_t steps = 0U;
    while (p.pos < p.len && !p.has_return && steps < 4096U) {
        skip_ws(&p);
        if (p.pos >= p.len) break;
        uint32_t prev_pos = p.pos;
        exec_stmt(&p);
        if (p.pos <= prev_pos) {
            p.pos = prev_pos + 1U;
        }
        steps++;
    }
    return true;
}

static const char* js_get_last_alert(void) { return g_last_alert; }
static const char* js_get_console_log(void) { return g_console_buf; }

static vev_js_api_t g_js_api;

void* vev_js_init(void* host_ctx) {
    g_host = (vev_host_services_t*)host_ctx;
    if (!g_host || g_host->abi_version != VEV_ENGINE_ABI_VERSION) return NULL;
    js_reset_ctx();
    g_js_api.abi_version = VEV_ENGINE_ABI_VERSION;
    g_js_api.reset_context = js_reset_ctx;
    g_js_api.eval = js_eval_code;
    g_js_api.get_last_alert = js_get_last_alert;
    g_js_api.get_console_log = js_get_console_log;
    return &g_js_api;
}
