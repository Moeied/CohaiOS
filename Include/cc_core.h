#ifndef CC_CORE_H
#define CC_CORE_H

#include <stdint.h>
#include <stdbool.h>

typedef void (*cc_log_fn)(const char* msg);

typedef struct {
    bool     success;
    uint32_t lines_compiled;
    uint32_t functions_compiled;
    uint32_t code_bytes;
    uint32_t data_bytes;
} cc_result_t;

/* Kompilerer C-kildekode til x86-64 assembly-tekst (for visning eller videre assemblering).
 * out_asm_text allokeres med malloc() og maa frigjores med free(). */
bool cc_compile_to_asm(const char* src_text,
                       uint32_t src_len,
                       cc_log_fn log_cb,
                       char** out_asm_text,
                       uint32_t* out_asm_len);

/* Kompilerer C-kildekode direkte til en kjorbar 64-bit ELF-binaerfil via libas_core.a.
 * out_elf_buf allokeres med malloc() og maa frigjores med free(). */
bool cc_compile_to_elf(const char* src_text,
                       uint32_t src_len,
                       cc_log_fn log_cb,
                       uint8_t** out_elf_buf,
                       uint32_t* out_elf_size,
                       cc_result_t* out_res);

/* --- Interne lexer/preprosessor-typer delt mellom cc_lex.c og cc_codegen.c --- */
typedef enum {
    TOK_EOF = 0,
    TOK_IDENT,
    TOK_NUM,
    TOK_STR,
    TOK_CHAR,
    /* Nøkkelord */
    TOK_INT,
    TOK_LONG,
    TOK_CHAR_KW,
    TOK_VOID,
    TOK_RETURN,
    TOK_IF,
    TOK_ELSE,
    TOK_WHILE,
    TOK_FOR,
    TOK_BREAK,
    TOK_CONTINUE,
    TOK_SIZEOF,
    TOK_EXTERN,
    TOK_STATIC,
    TOK_CONST,
    TOK_STRUCT,
    TOK_TYPEDEF,
    /* Operatorer og skilletegn */
    TOK_LPAREN,
    TOK_RPAREN,
    TOK_LBRACE,
    TOK_RBRACE,
    TOK_LBRACKET,
    TOK_RBRACKET,
    TOK_SEMI,
    TOK_COMMA,
    TOK_ASSIGN,
    TOK_PLUS,
    TOK_MINUS,
    TOK_STAR,
    TOK_SLASH,
    TOK_PERCENT,
    TOK_INC,
    TOK_DEC,
    TOK_PLUSEQ,
    TOK_MINUSEQ,
    TOK_EQ,
    TOK_NEQ,
    TOK_LT,
    TOK_LE,
    TOK_GT,
    TOK_GE,
    TOK_ANDAND,
    TOK_OROR,
    TOK_NOT,
    TOK_AMP,
    TOK_PIPE,
    TOK_CARET,
    TOK_TILDE,
    TOK_SHL,
    TOK_SHR,
    TOK_DOT,
    TOK_ARROW,
    TOK_COLON,
    TOK_QMARK
} cc_tok_kind_t;

typedef struct {
    cc_tok_kind_t kind;
    char          text[128];
    int64_t       num_val;
    uint32_t      line;
} cc_token_t;

typedef struct {
    cc_token_t* items;
    uint32_t    count;
    uint32_t    cap;
    uint32_t    pos;
} cc_tok_list_t;

bool cc_preprocess_and_lex(const char* src,
                           uint32_t src_len,
                           cc_log_fn log_cb,
                           cc_tok_list_t* out_list,
                           uint32_t* out_lines);
void cc_tok_list_free(cc_tok_list_t* list);

#endif /* CC_CORE_H */
