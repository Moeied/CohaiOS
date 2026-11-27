/* =======================================================================
 * FILE: Kernel/binfmt_flat.c
 * DESCRIPTION: Ren Flat Binary (.bin) Analysator for CohaiOS.
 * ======================================================================= */
#include "binfmt_flat.h"
#include "memory_manager.h"
#include <stddef.h>

static bool flat_har_bin_endelse(const char *filnavn) {
    if (!filnavn) return false;
    uint32_t len = 0;
    while (filnavn[len] != '\0') len++;
    if (len < 4U) return false;

    char c1 = filnavn[len - 4U];
    char c2 = filnavn[len - 3U];
    char c3 = filnavn[len - 2U];
    char c4 = filnavn[len - 1U];

    if (c2 >= 'A' && c2 <= 'Z') c2 = (char)(c2 + 32);
    if (c3 >= 'A' && c3 <= 'Z') c3 = (char)(c3 + 32);
    if (c4 >= 'A' && c4 <= 'Z') c4 = (char)(c4 + 32);

    return (c1 == '.' && c2 == 'b' && c3 == 'i' && c4 == 'n');
}

bool flat_gjenkjenn(const uint8_t *buffer, uint64_t buffer_bytes, const char *filnavn) {
    if (!buffer || buffer_bytes == 0ULL) return false;

    if (buffer_bytes >= sizeof(cohai_flat_header_t)) {
        const cohai_flat_header_t *hdr = (const cohai_flat_header_t *)buffer;
        if (hdr->magic == COHAI_FLAT_MAGIC && hdr->header_size >= sizeof(cohai_flat_header_t)) {
            return true;
        }
    }

    return flat_har_bin_endelse(filnavn);
}

bool flat_analyser_buffer(const uint8_t *flat_raw_buffer,
                          uint64_t buffer_pages,
                          const char *filnavn,
                          binfmt_parsed_image_t *out_image) {
    if (!out_image) return false;
    out_image->is_valid = false;

    uint64_t buffer_bytes = buffer_pages * PAGE_SIZE;
    if (!flat_gjenkjenn(flat_raw_buffer, buffer_bytes, filnavn)) return false;

    out_image->format            = BINFMT_FLAT;
    out_image->abi               = BINFMT_ABI_SYSV;
    out_image->subsystem         = 0U;
    out_image->raw_buffer        = (uint8_t *)flat_raw_buffer;
    out_image->raw_buffer_pages  = buffer_pages;
    out_image->link_base         = 0ULL;
    out_image->segment_count     = 1U;
    out_image->rel_section_count = 0U;
    out_image->dynsym_offset     = 0ULL;
    out_image->dynsym_size       = 0ULL;
    out_image->pe_reloc_rva      = 0U;
    out_image->pe_reloc_size     = 0U;
    out_image->pe_import_rva     = 0U;
    out_image->pe_import_size    = 0U;

    const cohai_flat_header_t *hdr = (const cohai_flat_header_t *)flat_raw_buffer;
    if (buffer_bytes >= sizeof(cohai_flat_header_t) &&
        hdr->magic == COHAI_FLAT_MAGIC &&
        hdr->header_size >= sizeof(cohai_flat_header_t) &&
        (uint64_t)hdr->header_size + hdr->code_size <= buffer_bytes &&
        hdr->entry_offset < hdr->code_size) {

        out_image->entry_offset                = hdr->entry_offset;
    out_image->total_mem_size              = hdr->code_size + hdr->bss_size;
    out_image->segments[0].file_offset     = (uint64_t)hdr->header_size;
    out_image->segments[0].relative_vaddr  = 0ULL;
    out_image->segments[0].file_size       = hdr->code_size;
    out_image->segments[0].mem_size        = hdr->code_size + hdr->bss_size;
    out_image->segments[0].characteristics = 0U;
        } else {
            /* Rå posisjonsuavhengig maskinkode fra offset 0 */
            out_image->entry_offset                = 0ULL;
            out_image->total_mem_size              = buffer_bytes;
            out_image->segments[0].file_offset     = 0ULL;
            out_image->segments[0].relative_vaddr  = 0ULL;
            out_image->segments[0].file_size       = buffer_bytes;
            out_image->segments[0].mem_size        = buffer_bytes;
            out_image->segments[0].characteristics = 0U;
        }

        out_image->is_valid = true;
        return true;
}
