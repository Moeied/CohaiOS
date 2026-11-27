#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "memory_manager.h"
#include "binfmt.h"
#include "binfmt_elf.h"
#include "binfmt_pe.h"
#include "binfmt_flat.h"
#include "program_loader.h"

extern bool scheduler_start_elf_program(binfmt_parsed_image_t *image, app_launch_context_t *ctx);

bool load_and_prepare_program_pages(uint8_t* fil_raw_buffer, uint32_t buffer_pages, app_launch_context_t* ctx) {
    if (!fil_raw_buffer || buffer_pages == 0 || !ctx) return false;

    uint64_t buffer_bytes = (uint64_t)buffer_pages * PAGE_SIZE;
    binfmt_parsed_image_t parsed_image;
    bool ok = false;

    if (elf_gjenkjenn(fil_raw_buffer)) {
        ok = elf_analyser_buffer(fil_raw_buffer, buffer_pages, &parsed_image);
    } else if (pe_gjenkjenn(fil_raw_buffer, buffer_bytes)) {
        ok = pe_analyser_buffer(fil_raw_buffer, buffer_pages, &parsed_image);
    } else if (flat_gjenkjenn(fil_raw_buffer, buffer_bytes, ctx->ren_filnavn)) {
        ok = flat_analyser_buffer(fil_raw_buffer, buffer_pages, ctx->ren_filnavn, &parsed_image);
    }

    if (!ok || !parsed_image.is_valid) {
        return false;
    }

    return scheduler_start_elf_program(&parsed_image, ctx);
}
