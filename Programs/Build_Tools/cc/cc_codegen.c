#include "cc_core.h"
#include <stddef.h>
extern void* malloc(uint32_t bytes);
extern void  free(void* ptr);
typedef struct {
char*    data;
uint32_t len;
uint32_t cap;
} str_buf_t;
static void sb_init(str_buf_t* b, uint32_t cap) {
b->data = (char*)malloc(cap);
b->len = 0;
b->cap = b->data ? cap : 0;
if (b->data) b->data[0] = '\0';
}
static void sb_free(str_buf_t* b) {
if (b && b->data) free(b->data);
if (b) { b->data = NULL; b->len = 0; b->cap = 0; }
}
static void sb_puts(str_buf_t* b, const char* s) {
if (!b || !s) return;
uint32_t slen = 0;
while (s[slen]) slen++;
if (b->len + slen + 2U > b->cap) {
uint32_t ncap = (b->cap == 0) ? 1024U : (b->cap * 2U);
while (ncap < b->len + slen + 2U) ncap = 2U;
char* nb = (char*)malloc(ncap);
if (!nb) return;
for (uint32_t i = 0; i < b->len; i++) nb[i] = b->data[i];
if (b->data) free(b->data);
b->data = nb;
b->cap = ncap;
}
for (uint32_t i = 0; i < slen; i++) b->data[b->len++] = s[i];
b->data[b->len] = '\0';
}
static void sb_put_int(str_buf_t* b, int64_t v) {
char tmp[31 + 1];
int idx = 0;
if (v < 0) {
sb_puts(b, "-");
v = -v;
}
if (v == 0) {
sb_puts(b, "0");
return;
}
uint64_t uv = (uint64_t)v;
while (uv > 0 && idx < 30) {
tmp[idx++] = (char)('0' + (uv % 10ULL));
uv /= 10ULL;
}
char out[31 + 1];
int o = 0;
while (idx > 0) out[o++] = tmp[--idx];
out[o] = '\0';
sb_puts(b, out);
}
typedef struct {
char    name[63 + 1];
int32_t rbp_off;
int     elem_size;
bool    is_array;
bool    is_global;
} cc_var_t;
typedef struct {
cc_tok_list_t* toks;
cc_log_fn      log_cb;
str_buf_t      code;
str_buf_t      data;
cc_var_t       vars[127 + 1];
uint32_t       var_cnt;
int32_t        stack_size;
uint32_t       label_seq;
uint32_t       str_seq;
uint32_t       func_cnt;
uint32_t       cur_func_end_lbl;
uint32_t       break_lbl;
uint32_t       cont_lbl;
bool           had_error;
} cc_ctx_t;
static bool s_eq(const char* a, const char* b) {
if (!a || !b) return false;
while (*a && *b) { if (*a != *b) return false; a++; b++; }
return *a == *b;
}
static void s_copy(char* dst, const char* src, uint32_t max_len) {
uint32_t i = 0;
while (src && src[i] && i + 1U < max_len) { dst[i] = src[i]; i++; }
dst[i] = '\0';
}
static cc_token_t* peek(cc_ctx_t* c) {
if (c->toks->pos < c->toks->count) return &c->toks->items[c->toks->pos];
return &c->toks->items[c->toks->count - 1U];
}
static cc_token_t* peek_n(cc_ctx_t* c, uint32_t n) {
if (c->toks->pos + n < c->toks->count) return &c->toks->items[c->toks->pos + n];
return &c->toks->items[c->toks->count - 1U];
}
static cc_token_t* consume(cc_ctx_t* c) {
cc_token_t* t = peek(c);
if (c->toks->pos + 1U < c->toks->count) c->toks->pos++;
return t;
}
static bool match(cc_ctx_t* c, cc_tok_kind_t k) {
if (peek(c)->kind == k) { consume(c); return true; }
return false;
}
static void cc_err(cc_ctx_t* c, const char* msg) {
if (c->had_error) return;
c->had_error = true;
if (c->log_cb) {
c->log_cb("C-kompileringsfeil: ");
c->log_cb(msg);
c->log_cb("\n");
}
}
static bool is_type_kw(cc_tok_kind_t k) {
return k == TOK_INT || k == TOK_LONG || k == TOK_CHAR_KW || k == TOK_VOID ||
k == TOK_CONST || k == TOK_STATIC || k == TOK_EXTERN || k == TOK_STRUCT;
}
static int parse_type_spec(cc_ctx_t* c, int* out_ptr_depth) {
int base_sz = 8;
while (peek(c)->kind == TOK_CONST || peek(c)->kind == TOK_STATIC || peek(c)->kind == TOK_EXTERN) consume(c);
cc_tok_kind_t k = peek(c)->kind;
if (k == TOK_CHAR_KW) { base_sz = 1; consume(c); }
else if (k == TOK_INT || k == TOK_LONG || k == TOK_VOID) { base_sz = 8; consume(c); }
else if (k == TOK_STRUCT) { consume(c); if (peek(c)->kind == TOK_IDENT) consume(c); base_sz = 8; }
int ptrs = 0;
while (match(c, TOK_STAR)) ptrs++;
if (out_ptr_depth) *out_ptr_depth = ptrs;
return (ptrs > 0) ? 8 : base_sz;
}
static cc_var_t* var_find(cc_ctx_t* c, const char* name) {
for (int i = (int)c->var_cnt - 1; i >= 0; i--) {
if (s_eq(c->vars[i].name, name)) return &c->vars[i];
}
return NULL;
}
static cc_var_t* var_add_local(cc_ctx_t* c, const char* name, int elem_size, int count, bool is_array) {
if (c->var_cnt >= 128U) { cc_err(c, "For mange lokale variabler"); return NULL; }
int total = elem_size * count;
if (total < 8) total = 8;
total = (total + 7) & ~7;
c->stack_size += total;
cc_var_t* v = &c->vars[c->var_cnt++];
s_copy(v->name, name, 64U);
v->rbp_off = -c->stack_size;
v->elem_size = elem_size;
v->is_array = is_array;
v->is_global = false;
return v;
}
static uint32_t add_string_literal(cc_ctx_t* c, const char* str) {
uint32_t id = c->str_seq++;
sb_puts(&c->data, "_str");
sb_put_int(&c->data, (int64_t)id);
sb_puts(&c->data, ": db ");
for (uint32_t i = 0; str[i] != '\0'; i++) {
sb_put_int(&c->data, (int64_t)(unsigned char)str[i]);
sb_puts(&c->data, ", ");
}
sb_puts(&c->data, "0\n");
return id;
}
static void emit_lbl(cc_ctx_t* c, const char* prefix, uint32_t id) {
sb_puts(&c->code, prefix);
sb_put_int(&c->code, (int64_t)id);
sb_puts(&c->code, ":\n");
}
static void emit_jmp(cc_ctx_t* c, const char* op, const char* prefix, uint32_t id) {
sb_puts(&c->code, "    ");
sb_puts(&c->code, op);
sb_puts(&c->code, " ");
sb_puts(&c->code, prefix);
sb_put_int(&c->code, (int64_t)id);
sb_puts(&c->code, "\n");
}
static void parse_expr(cc_ctx_t* c);
static void parse_stmt(cc_ctx_t* c);
static bool parse_lvalue_addr(cc_ctx_t* c, int* out_elem_sz) {
if (peek(c)->kind == TOK_STAR) {
consume(c);
parse_expr(c);
if (out_elem_sz) *out_elem_sz = 8;
return true;
}
if (peek(c)->kind != TOK_IDENT) return false;
cc_token_t* id = consume(c);
cc_var_t* v = var_find(c, id->text);
if (!v) { cc_err(c, id->text); return false; }
if (v->is_global) {
sb_puts(&c->code, "    mov rax, _g");
sb_puts(&c->code, v->name);
sb_puts(&c->code, "\n");
} else if (v->is_array) {
sb_puts(&c->code, "    lea rax, [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "]\n");
} else if (peek(c)->kind == TOK_LBRACKET) {
sb_puts(&c->code, "    mov rax, [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "]\n");
} else {
sb_puts(&c->code, "    lea rax, [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "]\n");
}
int esz = v->elem_size;
while (match(c, TOK_LBRACKET)) {
sb_puts(&c->code, "    push rax\n");
parse_expr(c);
if (!match(c, TOK_RBRACKET)) { cc_err(c, "Forventet ]"); return false; }
if (esz > 1) {
sb_puts(&c->code, "    mov rcx, ");
sb_put_int(&c->code, (int64_t)esz);
sb_puts(&c->code, "\n    imul rax, rcx\n");
}
sb_puts(&c->code, "    pop rcx\n    add rax, rcx\n");
}
if (out_elem_sz) *out_elem_sz = esz;
return true;
}
static void parse_primary(cc_ctx_t* c) {
cc_token_t* t = peek(c);
if (t->kind == TOK_NUM) {
consume(c);
sb_puts(&c->code, "    mov rax, ");
sb_put_int(&c->code, t->num_val);
sb_puts(&c->code, "\n");
return;
}
if (t->kind == TOK_STR) {
consume(c);
uint32_t sid = add_string_literal(c, t->text);
sb_puts(&c->code, "    mov rax, _str");
sb_put_int(&c->code, (int64_t)sid);
sb_puts(&c->code, "\n");
return;
}
if (match(c, TOK_LPAREN)) {
if (is_type_kw(peek(c)->kind)) {
int pd = 0;
parse_type_spec(c, &pd);
if (!match(c, TOK_RPAREN)) cc_err(c, "Forventet ) etter type-cast");
parse_primary(c);
return;
}
parse_expr(c);
if (!match(c, TOK_RPAREN)) cc_err(c, "Forventet )");
return;
}
if (match(c, TOK_SIZEOF)) {
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter sizeof"); return; }
int sz = 8;
if (is_type_kw(peek(c)->kind)) {
int pd = 0;
sz = parse_type_spec(c, &pd);
} else if (peek(c)->kind == TOK_IDENT) {
cc_token_t* id = consume(c);
cc_var_t* v = var_find(c, id->text);
if (v) sz = v->elem_size;
}
if (!match(c, TOK_RPAREN)) cc_err(c, "Forventet ) etter sizeof");
sb_puts(&c->code, "    mov rax, ");
sb_put_int(&c->code, (int64_t)sz);
sb_puts(&c->code, "\n");
return;
}
if (t->kind == TOK_IDENT) {
if (peek_n(c, 1)->kind == TOK_LPAREN) {
cc_token_t* fn = consume(c);
consume(c);
int argc = 0;
if (peek(c)->kind != TOK_RPAREN) {
while (!c->had_error) {
parse_expr(c);
sb_puts(&c->code, "    push rax\n");
argc++;
if (!match(c, TOK_COMMA)) break;
}
}
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) i funksjonskall"); return; }
const char* arg_regs[5 + 1] = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };
for (int i = argc - 1; i >= 0; i--) {
if (i < 6) {
sb_puts(&c->code, "    pop ");
sb_puts(&c->code, arg_regs[i]);
sb_puts(&c->code, "\n");
} else {
sb_puts(&c->code, "    pop rax\n");
}
}
sb_puts(&c->code, "    call ");
sb_puts(&c->code, fn->text);
sb_puts(&c->code, "\n");
return;
}
cc_var_t* v = var_find(c, t->text);
if (!v) {
cc_err(c, t->text);
consume(c);
return;
}
bool is_arr_base = v->is_array && peek_n(c, 1)->kind != TOK_LBRACKET;
int esz = 8;
if (!parse_lvalue_addr(c, &esz)) return;
if (!is_arr_base) {
if (esz == 1) sb_puts(&c->code, "    movzxb rax, [rax + 0]\n");
else sb_puts(&c->code, "    mov rax, [rax + 0]\n");
}
if (match(c, TOK_INC)) {
sb_puts(&c->code, "    mov rcx, rax\n    add rcx, 1\n");
} else if (match(c, TOK_DEC)) {
sb_puts(&c->code, "    mov rcx, rax\n    sub rcx, 1\n");
}
return;
}
cc_err(c, "Uventet token i uttrykk");
consume(c);
}
static void parse_unary(cc_ctx_t* c) {
if (match(c, TOK_MINUS)) {
parse_unary(c);
sb_puts(&c->code, "    mov rcx, rax\n    mov rax, 0\n    sub rax, rcx\n");
return;
}
if (match(c, TOK_PLUS)) {
parse_unary(c);
return;
}
if (match(c, TOK_NOT)) {
parse_unary(c);
uint32_t l_zero = c->label_seq++;
uint32_t l_done = c->label_seq++;
sb_puts(&c->code, "    cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_zero);
sb_puts(&c->code, "    mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_done);
emit_lbl(c, "__L", l_zero);
sb_puts(&c->code, "    mov rax, 1\n");
emit_lbl(c, "__L", l_done);
return;
}
if (match(c, TOK_AMP)) {
int esz = 8;
parse_lvalue_addr(c, &esz);
return;
}
if (match(c, TOK_STAR)) {
parse_unary(c);
sb_puts(&c->code, "    mov rax, [rax + 0]\n");
return;
}
parse_primary(c);
}
static void parse_mul(cc_ctx_t* c) {
parse_unary(c);
while (peek(c)->kind == TOK_STAR || peek(c)->kind == TOK_SLASH || peek(c)->kind == TOK_PERCENT) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, "    push rax\n");
parse_unary(c);
sb_puts(&c->code, "    mov rcx, rax\n    pop rax\n");
if (op == TOK_STAR) {
sb_puts(&c->code, "    imul rax, rcx\n");
} else if (op == TOK_SLASH) {
sb_puts(&c->code, "    cqo\n    idiv rcx\n");
} else {
sb_puts(&c->code, "    cqo\n    idiv rcx\n    mov rax, rdx\n");
}
}
}
static void parse_add(cc_ctx_t* c) {
parse_mul(c);
while (peek(c)->kind == TOK_PLUS || peek(c)->kind == TOK_MINUS) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, "    push rax\n");
parse_mul(c);
sb_puts(&c->code, "    mov rcx, rax\n    pop rax\n");
if (op == TOK_PLUS) sb_puts(&c->code, "    add rax, rcx\n");
else sb_puts(&c->code, "    sub rax, rcx\n");
}
}
static void parse_rel(cc_ctx_t* c) {
parse_add(c);
while (peek(c)->kind == TOK_LT || peek(c)->kind == TOK_LE ||
peek(c)->kind == TOK_GT || peek(c)->kind == TOK_GE) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, "    push rax\n");
parse_add(c);
sb_puts(&c->code, "    mov rcx, rax\n    pop rax\n    cmp rax, rcx\n");
uint32_t l_true = c->label_seq++;
uint32_t l_end  = c->label_seq++;
const char* jmp_op = "jl";
if (op == TOK_LE) jmp_op = "jle";
else if (op == TOK_GT) jmp_op = "jg";
else if (op == TOK_GE) jmp_op = "jge";
emit_jmp(c, jmp_op, "__L", l_true);
sb_puts(&c->code, "    mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_true);
sb_puts(&c->code, "    mov rax, 1\n");
emit_lbl(c, "__L", l_end);
}
}
static void parse_eq(cc_ctx_t* c) {
parse_rel(c);
while (peek(c)->kind == TOK_EQ || peek(c)->kind == TOK_NEQ) {
cc_tok_kind_t op = consume(c)->kind;
sb_puts(&c->code, "    push rax\n");
parse_rel(c);
sb_puts(&c->code, "    mov rcx, rax\n    pop rax\n    cmp rax, rcx\n");
uint32_t l_true = c->label_seq++;
uint32_t l_end  = c->label_seq++;
emit_jmp(c, (op == TOK_EQ) ? "je" : "jne", "__L", l_true);
sb_puts(&c->code, "    mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_true);
sb_puts(&c->code, "    mov rax, 1\n");
emit_lbl(c, "__L", l_end);
}
}
static void parse_and(cc_ctx_t* c) {
parse_eq(c);
while (match(c, TOK_ANDAND)) {
uint32_t l_false = c->label_seq++;
uint32_t l_end   = c->label_seq++;
sb_puts(&c->code, "    cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_false);
parse_eq(c);
sb_puts(&c->code, "    cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_false);
sb_puts(&c->code, "    mov rax, 1\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_false);
sb_puts(&c->code, "    mov rax, 0\n");
emit_lbl(c, "__L", l_end);
}
}
static void parse_or(cc_ctx_t* c) {
parse_and(c);
while (match(c, TOK_OROR)) {
uint32_t l_true = c->label_seq++;
uint32_t l_end  = c->label_seq++;
sb_puts(&c->code, "    cmp rax, 0\n");
emit_jmp(c, "jne", "__L", l_true);
parse_and(c);
sb_puts(&c->code, "    cmp rax, 0\n");
emit_jmp(c, "jne", "__L", l_true);
sb_puts(&c->code, "    mov rax, 0\n");
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_true);
sb_puts(&c->code, "    mov rax, 1\n");
emit_lbl(c, "__L", l_end);
}
}
static bool looks_like_assign(cc_ctx_t* c) {
uint32_t save = c->toks->pos;
bool res = false;
if (peek(c)->kind == TOK_STAR) {
while (peek(c)->kind == TOK_STAR) consume(c);
}
if (peek(c)->kind == TOK_IDENT) {
consume(c);
while (peek(c)->kind == TOK_LBRACKET) {
int depth = 1;
consume(c);
while (peek(c)->kind != TOK_EOF && depth > 0) {
if (peek(c)->kind == TOK_LBRACKET) depth++;
else if (peek(c)->kind == TOK_RBRACKET) depth--;
consume(c);
}
}
cc_tok_kind_t k = peek(c)->kind;
if (k == TOK_ASSIGN || k == TOK_PLUSEQ || k == TOK_MINUSEQ || k == TOK_INC || k == TOK_DEC) {
res = true;
}
}
c->toks->pos = save;
return res;
}
static void parse_expr(cc_ctx_t* c) {
if (looks_like_assign(c)) {
int esz = 8;
if (!parse_lvalue_addr(c, &esz)) return;
sb_puts(&c->code, "    push rax\n");
cc_tok_kind_t op = consume(c)->kind;
if (op == TOK_INC || op == TOK_DEC) {
sb_puts(&c->code, "    pop rcx\n");
if (esz == 1) sb_puts(&c->code, "    movzxb rax, [rcx + 0]\n");
else sb_puts(&c->code, "    mov rax, [rcx + 0]\n");
if (op == TOK_INC) sb_puts(&c->code, "    add rax, 1\n");
else sb_puts(&c->code, "    sub rax, 1\n");
if (esz == 1) sb_puts(&c->code, "    movb [rcx + 0], rax\n");
else sb_puts(&c->code, "    mov [rcx + 0], rax\n");
return;
}
parse_expr(c);
sb_puts(&c->code, "    pop rcx\n");
if (op == TOK_PLUSEQ || op == TOK_MINUSEQ) {
sb_puts(&c->code, "    mov rdx, [rcx + 0]\n");
if (op == TOK_PLUSEQ) sb_puts(&c->code, "    add rdx, rax\n");
else sb_puts(&c->code, "    sub rdx, rax\n");
sb_puts(&c->code, "    mov rax, rdx\n");
}
if (esz == 1) sb_puts(&c->code, "    movb [rcx + 0], rax\n");
else sb_puts(&c->code, "    mov [rcx + 0], rax\n");
return;
}
parse_or(c);
}
static void parse_block(cc_ctx_t* c) {
if (!match(c, TOK_LBRACE)) { cc_err(c, "Forventet {"); return; }
uint32_t saved_vars = c->var_cnt;
while (!c->had_error && peek(c)->kind != TOK_RBRACE && peek(c)->kind != TOK_EOF) {
parse_stmt(c);
}
if (!match(c, TOK_RBRACE)) cc_err(c, "Forventet }");
c->var_cnt = saved_vars;
}
static void parse_var_decl(cc_ctx_t* c) {
int ptr_d = 0;
int esz = parse_type_spec(c, &ptr_d);
while (!c->had_error) {
while (match(c, TOK_STAR)) esz = 8;
if (peek(c)->kind != TOK_IDENT) { cc_err(c, "Forventet variabelnavn"); return; }
cc_token_t* id = consume(c);
int count = 1;
bool is_arr = false;
if (match(c, TOK_LBRACKET)) {
is_arr = true;
if (peek(c)->kind == TOK_NUM) {
count = (int)consume(c)->num_val;
if (count <= 0) count = 1;
} else {
count = 64;
}
if (!match(c, TOK_RBRACKET)) { cc_err(c, "Forventet ]"); return; }
}
cc_var_t* v = var_add_local(c, id->text, esz, count, is_arr);
if (!v) return;
if (match(c, TOK_ASSIGN)) {
parse_expr(c);
if (esz == 1 && !is_arr) {
sb_puts(&c->code, "    movb [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "], rax\n");
} else {
sb_puts(&c->code, "    mov [rbp ");
sb_put_int(&c->code, (int64_t)v->rbp_off);
sb_puts(&c->code, "], rax\n");
}
}
if (!match(c, TOK_COMMA)) break;
}
if (!match(c, TOK_SEMI)) cc_err(c, "Forventet ; etter deklarasjon");
}
static void parse_stmt(cc_ctx_t* c) {
if (peek(c)->kind == TOK_LBRACE) {
parse_block(c);
return;
}
if (match(c, TOK_SEMI)) return;
if (is_type_kw(peek(c)->kind)) {
parse_var_decl(c);
return;
}
if (match(c, TOK_RETURN)) {
if (peek(c)->kind != TOK_SEMI) {
parse_expr(c);
} else {
sb_puts(&c->code, "    mov rax, 0\n");
}
if (!match(c, TOK_SEMI)) cc_err(c, "Forventet ; etter return");
emit_jmp(c, "jmp", "__L", c->cur_func_end_lbl);
return;
}
if (match(c, TOK_IF)) {
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter if"); return; }
parse_expr(c);
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) etter if"); return; }
uint32_t l_else = c->label_seq++;
uint32_t l_end  = c->label_seq++;
sb_puts(&c->code, "    cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_else);
parse_stmt(c);
if (match(c, TOK_ELSE)) {
emit_jmp(c, "jmp", "__L", l_end);
emit_lbl(c, "__L", l_else);
parse_stmt(c);
emit_lbl(c, "__L", l_end);
} else {
emit_lbl(c, "__L", l_else);
}
return;
}
if (match(c, TOK_WHILE)) {
uint32_t l_cond = c->label_seq++;
uint32_t l_end  = c->label_seq++;
uint32_t prev_b = c->break_lbl, prev_c = c->cont_lbl;
c->break_lbl = l_end;
c->cont_lbl  = l_cond;
emit_lbl(c, "__L", l_cond);
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter while"); return; }
parse_expr(c);
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) etter while"); return; }
sb_puts(&c->code, "    cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_end);
parse_stmt(c);
emit_jmp(c, "jmp", "__L", l_cond);
emit_lbl(c, "__L", l_end);
c->break_lbl = prev_b;
c->cont_lbl  = prev_c;
return;
}
if (match(c, TOK_FOR)) {
if (!match(c, TOK_LPAREN)) { cc_err(c, "Forventet ( etter for"); return; }
uint32_t saved_vars = c->var_cnt;
if (is_type_kw(peek(c)->kind)) {
parse_var_decl(c);
} else if (!match(c, TOK_SEMI)) {
parse_expr(c);
match(c, TOK_SEMI);
}
uint32_t l_cond = c->label_seq++;
uint32_t l_step = c->label_seq++;
uint32_t l_body = c->label_seq++;
uint32_t l_end  = c->label_seq++;
uint32_t prev_b = c->break_lbl, prev_c = c->cont_lbl;
c->break_lbl = l_end;
c->cont_lbl  = l_step;
emit_lbl(c, "__L", l_cond);
if (peek(c)->kind != TOK_SEMI) {
parse_expr(c);
sb_puts(&c->code, "    cmp rax, 0\n");
emit_jmp(c, "je", "__L", l_end);
}
match(c, TOK_SEMI);
emit_jmp(c, "jmp", "__L", l_body);
emit_lbl(c, "__L", l_step);
if (peek(c)->kind != TOK_RPAREN) {
parse_expr(c);
}
match(c, TOK_RPAREN);
emit_jmp(c, "jmp", "__L", l_cond);
emit_lbl(c, "__L", l_body);
parse_stmt(c);
emit_jmp(c, "jmp", "__L", l_step);
emit_lbl(c, "__L", l_end);
c->break_lbl = prev_b;
c->cont_lbl  = prev_c;
c->var_cnt   = saved_vars;
return;
}
if (match(c, TOK_BREAK)) {
match(c, TOK_SEMI);
emit_jmp(c, "jmp", "__L", c->break_lbl);
return;
}
if (match(c, TOK_CONTINUE)) {
match(c, TOK_SEMI);
emit_jmp(c, "jmp", "__L", c->cont_lbl);
return;
}
parse_expr(c);
if (!match(c, TOK_SEMI)) cc_err(c, "Forventet ; etter uttrykk");
}
static void emit_builtin_runtime(cc_ctx_t* c) {
    sb_puts(&c->code,
        ".text\n"
        "_start:\n"
        "    mov rdi, 0\n"
        "    mov rsi, 0\n"
        "    call main\n"
        "    mov rbx, rax\n"
        "    mov rax, 10\n"
        "    int 0x80\n"
        "__hang:\n"
        "    hlt\n"
        "    jmp __hang\n\n"

        "exit:\n"
        "    mov rbx, rdi\n"
        "    mov rax, 10\n"
        "    int 0x80\n"
        "    jmp __hang\n\n"

        "strlen:\n"
        "    mov rax, 0\n"
        "__strlen_lp:\n"
        "    movzxb rcx, [rdi + 0]\n"
        "    cmp rcx, 0\n"
        "    je __strlen_done\n"
        "    add rax, 1\n"
        "    add rdi, 1\n"
        "    jmp __strlen_lp\n"
        "__strlen_done:\n"
        "    ret\n\n"

        "puts:\n"
        "    mov rdx, rdi\n"
        "    mov rax, 18\n"
        "    int 0x80\n"
        "    mov rdx, __rt_nl\n"
        "    mov rax, 18\n"
        "    int 0x80\n"
        "    mov rax, 12\n"
        "    int 0x80\n"
        "    mov rax, 0\n"
        "    ret\n\n"

        "putchar:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 16\n"
        "    lea rdx, [rbp - 8]\n"
        "    movb [rdx + 0], rdi\n"
        "    mov r8, 0\n"
        "    movb [rdx + 1], r8\n"
        "    mov rax, 18\n"
        "    int 0x80\n"
        "    mov rax, 12\n"
        "    int 0x80\n"
        "    mov rax, rdi\n"
        "    mov rsp, rbp\n"
        "    pop rbp\n"
        "    ret\n\n"

        "print_int:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 64\n"
        "    mov rax, rdi\n"
        "    cmp rax, 0\n"
        "    jge __pi_pos\n"
        "    push rax\n"
        "    mov rdi, 45\n"
        "    call putchar\n"
        "    pop rcx\n"
        "    mov rax, 0\n"
        "    sub rax, rcx\n"
        "__pi_pos:\n"
        "    lea rsi, [rbp - 8]\n"
        "    mov r8, 0\n"
        "    movb [rsi + 0], r8\n"
        "    cmp rax, 0\n"
        "    jne __pi_loop\n"
        "    sub rsi, 1\n"
        "    mov r8, 48\n"
        "    movb [rsi + 0], r8\n"
        "    jmp __pi_out\n"
        "__pi_loop:\n"
        "    cmp rax, 0\n"
        "    je __pi_out\n"
        "    sub rsi, 1\n"
        "    mov rcx, 10\n"
        "    cqo\n"
        "    idiv rcx\n"
        "    add rdx, 48\n"
        "    movb [rsi + 0], rdx\n"
        "    jmp __pi_loop\n"
        "__pi_out:\n"
        "    mov rdx, rsi\n"
        "    mov rax, 18\n"
        "    int 0x80\n"
        "    mov rsp, rbp\n"
        "    pop rbp\n"
        "    ret\n\n"

        "__pf_flush:\n"
        "    cmp r13, 0\n"
        "    je __pf_fl_done\n"
        "    mov r8, 0\n"
        "    mov rcx, r12\n"
        "    add rcx, r13\n"
        "    movb [rcx + 0], r8\n"
        "    mov rdx, r12\n"
        "    mov rax, 18\n"
        "    int 0x80\n"
        "    mov r13, 0\n"
        "__pf_fl_done:\n"
        "    ret\n\n"

        "printf:\n"
        "    push rbp\n"
        "    mov rbp, rsp\n"
        "    sub rsp, 336\n"
        "    push r12\n"
        "    push r13\n"
        "    mov [rbp - 8], rdi\n"
        "    mov [rbp - 16], rsi\n"
        "    mov [rbp - 24], rdx\n"
        "    mov [rbp - 32], rcx\n"
        "    mov rax, 1\n"
        "    mov [rbp - 40], rax\n"
        "    lea r12, [rbp - 304]\n"
        "    mov r13, 0\n"
        "__pf_lp:\n"
        "    mov rdi, [rbp - 8]\n"
        "    movzxb rax, [rdi + 0]\n"
        "    cmp rax, 0\n"
        "    je __pf_done\n"
        "    cmp rax, 37\n"
        "    je __pf_fmt\n"
        "    mov rcx, r12\n"
        "    add rcx, r13\n"
        "    movb [rcx + 0], rax\n"
        "    add r13, 1\n"
        "    cmp r13, 240\n"
        "    jl __pf_adv\n"
        "    call __pf_flush\n"
        "__pf_adv:\n"
        "    mov rdi, [rbp - 8]\n"
        "    add rdi, 1\n"
        "    mov [rbp - 8], rdi\n"
        "    jmp __pf_lp\n"
        "__pf_fmt:\n"
        "    call __pf_flush\n"
        "    mov rdi, [rbp - 8]\n"
        "    add rdi, 1\n"
        "    mov [rbp - 8], rdi\n"
        "    movzxb rax, [rdi + 0]\n"
        "    cmp rax, 0\n"
        "    je __pf_done\n"
        "    cmp rax, 37\n"
        "    jne __pf_not_pct\n"
        "    mov rdi, 37\n"
        "    call putchar\n"
        "    jmp __pf_next\n"
        "__pf_not_pct:\n"
        "    mov rcx, [rbp - 40]\n"
        "    mov rdx, rcx\n"
        "    add rdx, 1\n"
        "    mov [rbp - 40], rdx\n"
        "    mov r8, 0\n"
        "    cmp rcx, 1\n"
        "    jne __pf_a2\n"
        "    mov r8, [rbp - 16]\n"
        "    jmp __pf_dispatch\n"
        "__pf_a2:\n"
        "    cmp rcx, 2\n"
        "    jne __pf_a3\n"
        "    mov r8, [rbp - 24]\n"
        "    jmp __pf_dispatch\n"
        "__pf_a3:\n"
        "    mov r8, [rbp - 32]\n"
        "__pf_dispatch:\n"
        "    cmp rax, 115\n"
        "    jne __pf_chk_d\n"
        "    mov rdx, r8\n"
        "    mov rax, 18\n"
        "    int 0x80\n"
        "    jmp __pf_next\n"
        "__pf_chk_d:\n"
        "    cmp rax, 100\n"
        "    jne __pf_chk_c\n"
        "    mov rdi, r8\n"
        "    call print_int\n"
        "    jmp __pf_next\n"
        "__pf_chk_c:\n"
        "    mov rdi, r8\n"
        "    call putchar\n"
        "__pf_next:\n"
        "    mov rdi, [rbp - 8]\n"
        "    add rdi, 1\n"
        "    mov [rbp - 8], rdi\n"
        "    jmp __pf_lp\n"
        "__pf_done:\n"
        "    call __pf_flush\n"
        "    mov rax, 12\n"
        "    int 0x80\n"
        "    pop r13\n"
        "    pop r12\n"
        "    mov rax, 0\n"
        "    mov rsp, rbp\n"
        "    pop rbp\n"
        "    ret\n\n"

        "malloc:\n"
        "    push rdi\n"
        "    mov rax, 0\n"
        "    int 0x80\n"
        "    pop rbx\n"
        "    cmp rax, 0\n"
        "    je __malloc_fail\n"
        "    mov rdx, rax\n"
        "    add rdx, 600\n"
        "    mov r8, 0\n"
        "    mov [rdx + 0], r8\n"
        "    push rdx\n"
        "    mov rcx, 600\n"
        "    mov rax, 16\n"
        "    int 0x80\n"
        "    pop rdx\n"
        "    mov rax, [rdx + 0]\n"
        "    mov r8, 0\n"
        "    mov [rdx + 0], r8\n"
        "    ret\n"
        "__malloc_fail:\n"
        "    mov rax, 0\n"
        "    ret\n\n"

        "free:\n"
        "    cmp rdi, 0\n"
        "    je __free_done\n"
        "    push rdi\n"
        "    mov rax, 0\n"
        "    int 0x80\n"
        "    pop rdi\n"
        "    cmp rax, 0\n"
        "    je __free_done\n"
        "    mov rdx, rax\n"
        "    add rdx, 600\n"
        "    mov [rdx + 0], rdi\n"
        "    push rdx\n"
        "    mov rcx, 600\n"
        "    mov rax, 17\n"
        "    int 0x80\n"
        "    pop rdx\n"
        "    mov r8, 0\n"
        "    mov [rdx + 0], r8\n"
        "__free_done:\n"
        "    ret\n\n"
    );
    sb_puts(&c->data,
        ".data\n"
        "__rt_nl: db 10, 0\n"
        "__rt_ch: db 0, 0\n"
    );
}
static void parse_top_level(cc_ctx_t* c) {
while (!c->had_error && peek(c)->kind != TOK_EOF) {
if (match(c, TOK_SEMI)) continue;
if (match(c, TOK_TYPEDEF)) {
while (peek(c)->kind != TOK_SEMI && peek(c)->kind != TOK_EOF) consume(c);
match(c, TOK_SEMI);
continue;
}
int pd = 0;
int esz = parse_type_spec(c, &pd);
if (peek(c)->kind != TOK_IDENT) { cc_err(c, "Forventet funksjons- eller variabelnavn"); return; }
cc_token_t* name = consume(c);
if (match(c, TOK_LPAREN)) {
uint32_t saved_vars = c->var_cnt;
c->stack_size = 0;
char param_names[5 + 1][63 + 1];
int param_esz[5 + 1];
int param_cnt = 0;
if (!match(c, TOK_RPAREN)) {
if (peek(c)->kind == TOK_VOID && peek_n(c, 1)->kind == TOK_RPAREN) {
consume(c);
match(c, TOK_RPAREN);
} else {
while (!c->had_error) {
int ppd = 0;
int pesz = parse_type_spec(c, &ppd);
if (peek(c)->kind == TOK_IDENT && param_cnt < 6) {
s_copy(param_names[param_cnt], consume(c)->text, 64U);
param_esz[param_cnt] = pesz;
param_cnt++;
}
if (!match(c, TOK_COMMA)) break;
}
if (!match(c, TOK_RPAREN)) { cc_err(c, "Forventet ) i parameterliste"); return; }
}
}
if (match(c, TOK_SEMI)) {
c->var_cnt = saved_vars;
continue;
}
c->func_cnt++;
uint32_t end_lbl = c->label_seq++;
c->cur_func_end_lbl = end_lbl;
sb_puts(&c->code, name->text);
sb_puts(&c->code, ":\n    push rbp\n    mov rbp, rsp\n    sub rsp, 512\n");
const char* arg_regs[5 + 1] = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };
for (int i = 0; i < param_cnt; i++) {
cc_var_t* pv = var_add_local(c, param_names[i], param_esz[i], 1, false);
if (pv) {
sb_puts(&c->code, "    mov [rbp ");
sb_put_int(&c->code, (int64_t)pv->rbp_off);
sb_puts(&c->code, "], ");
sb_puts(&c->code, arg_regs[i]);
sb_puts(&c->code, "\n");
}
}
parse_block(c);
sb_puts(&c->code, "    mov rax, 0\n");
emit_lbl(c, "__L", end_lbl);
sb_puts(&c->code, "    mov rsp, rbp\n    pop rbp\n    ret\n\n");
c->var_cnt = saved_vars;
continue;
}
int64_t init_val = 0;
if (match(c, TOK_ASSIGN)) {
if (peek(c)->kind == TOK_NUM) init_val = consume(c)->num_val;
else if (peek(c)->kind == TOK_MINUS && peek_n(c, 1)->kind == TOK_NUM) {
consume(c);
init_val = -consume(c)->num_val;
}
}
match(c, TOK_SEMI);
if (c->var_cnt < 128U) {
cc_var_t* gv = &c->vars[c->var_cnt++];
s_copy(gv->name, name->text, 64U);
gv->rbp_off = 0;
gv->elem_size = esz;
gv->is_array = false;
gv->is_global = true;
sb_puts(&c->data, "_g");
sb_puts(&c->data, name->text);
sb_puts(&c->data, ": db ");
for (int b = 0; b < 8; b++) {
sb_put_int(&c->data, (init_val >> (b * 8)) & 0xFF);
if (b < 7) sb_puts(&c->data, ", ");
}
sb_puts(&c->data, "\n");
}
}
}
bool cc_compile_to_asm(const char* src_text,
uint32_t src_len,
cc_log_fn log_cb,
char** out_asm_text,
uint32_t* out_asm_len) {
if (!src_text || src_len == 0 || !out_asm_text || !out_asm_len) return false;
cc_tok_list_t toks;
uint32_t lines = 0;
if (!cc_preprocess_and_lex(src_text, src_len, log_cb, &toks, &lines)) {
return false;
}
cc_ctx_t ctx;
ctx.toks = &toks;
ctx.log_cb = log_cb;
ctx.var_cnt = 0;
ctx.stack_size = 0;
ctx.label_seq = 1;
ctx.str_seq = 1;
ctx.func_cnt = 0;
ctx.cur_func_end_lbl = 0;
ctx.break_lbl = 0;
ctx.cont_lbl = 0;
ctx.had_error = false;
sb_init(&ctx.code, 4096U);
sb_init(&ctx.data, 1024U);
emit_builtin_runtime(&ctx);
parse_top_level(&ctx);
cc_tok_list_free(&toks);
if (ctx.had_error) {
sb_free(&ctx.code);
sb_free(&ctx.data);
return false;
}
str_buf_t full;
sb_init(&full, ctx.code.len + ctx.data.len + 64U);
sb_puts(&full, ctx.code.data);
sb_puts(&full, "\n");
sb_puts(&full, ctx.data.data);
sb_free(&ctx.code);
sb_free(&ctx.data);
*out_asm_text = full.data;
*out_asm_len  = full.len;
return true;
}
