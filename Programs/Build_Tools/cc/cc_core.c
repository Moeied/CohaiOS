#include "cc_core.h"
#include "as_core.h"
#include <stddef.h>

extern void free(void* ptr);

bool cc_compile_to_elf(const char* src_text,
                       uint32_t src_len,
                       cc_log_fn log_cb,
                       uint8_t** out_elf_buf,
                       uint32_t* out_elf_size,
                       cc_result_t* out_res) {
    if (!src_text || src_len == 0 || !out_elf_buf || !out_elf_size) return false;

    char* asm_text = NULL;
    uint32_t asm_len = 0;
    if (!cc_compile_to_asm(src_text, src_len, log_cb, &asm_text, &asm_len)) {
        return false;
    }

    as_result_t ares;
    ares.success = false;
    ares.lines_assembled = 0;
    ares.code_bytes = 0;
    ares.data_bytes = 0;
    ares.symbol_count = 0;

    bool ok = as_assemble_to_elf(asm_text, asm_len, log_cb, out_elf_buf, out_elf_size, &ares);
    free(asm_text);

    if (out_res) {
        out_res->success            = ok;
        out_res->lines_compiled     = ares.lines_assembled;
        out_res->functions_compiled = 0;
        out_res->code_bytes         = ares.code_bytes;
        out_res->data_bytes         = ares.data_bytes;
    }
    return ok;
}
