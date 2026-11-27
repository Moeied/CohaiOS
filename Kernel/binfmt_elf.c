/* =======================================================================
 * FILE: Kernel/binfmt_elf.c
 * DESCRIPTION: Ren ELF64-analysator for CohaiOS.
 *              Leser sekjoner og beregner relative offsets uten å røre RAM.
 * ======================================================================= */
#include "binfmt_elf.h"
#include <stddef.h>
#include <stdbool.h>

#ifndef EI_NIDENT
#define EI_NIDENT  16
#endif

#define ELFCLASS64 2
#define EM_X86_64  62

#ifndef PT_LOAD
#define PT_LOAD    1
#endif

#ifndef ET_EXEC
#define ET_EXEC    2
#endif

#ifndef ET_DYN
#define ET_DYN     3
#endif

#ifndef SHT_RELA
#define SHT_RELA   4
#endif

#ifndef SHT_REL
#define SHT_REL    9
#endif

#ifndef SHT_DYNSYM
#define SHT_DYNSYM 11
#endif

/* -----------------------------------------------------------------------
 * Strukturer – matcher 64-bit ELF64-formatet.
 * ----------------------------------------------------------------------- */
typedef struct {
    uint8_t  e_ident[EI_NIDENT];
    uint16_t e_type;      uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;     uint64_t e_phoff;
    uint64_t e_shoff;     uint32_t e_flags;
    uint16_t e_ehsize;    uint16_t e_phentsize;
    uint16_t e_phnum;     uint16_t e_shentsize;
    uint16_t e_shnum;     uint16_t e_shstrndx;
} __attribute__((packed)) Elf64_Ehdr;

typedef struct {
    uint32_t p_type;      uint32_t p_flags;
    uint64_t p_offset;    uint64_t p_vaddr;
    uint64_t p_paddr;     uint64_t p_filesz;
    uint64_t p_memsz;     uint64_t p_align;
} __attribute__((packed)) Elf64_Phdr;

typedef struct {
    uint32_t sh_name;     uint32_t sh_type;
    uint64_t sh_flags;    uint64_t sh_addr;
    uint64_t sh_offset;   uint64_t sh_size;
    uint32_t sh_link;     uint32_t sh_info;
    uint64_t sh_addralign;uint64_t sh_entsize;
} __attribute__((packed)) Elf64_Shdr;

/* -----------------------------------------------------------------------
 * HELPER: Er bufferet en gyldig 64-bit ELF-fil?
 * ----------------------------------------------------------------------- */
bool elf_gjenkjenn(const uint8_t *buffer)
{
    if (!buffer) return false;
    return (buffer[0] == 0x7F &&
    buffer[1] == 'E'  &&
    buffer[2] == 'L'  &&
    buffer[3] == 'F'  &&
    buffer[4] == ELFCLASS64);
}

/* -----------------------------------------------------------------------
 * Analyse av ELF64-buffer. Fyller ut strukturen `elf_parsed_image_t`.
 * ----------------------------------------------------------------------- */
bool elf_analyser_buffer(const uint8_t *elf_raw_buffer,
                         uint64_t       buffer_pages,
                         elf_parsed_image_t *out_image)
{
    if (!out_image || !elf_gjenkjenn(elf_raw_buffer)) {
        if (out_image) out_image->is_valid = false;
        return false;
    }

    const Elf64_Ehdr *ehdr = (const Elf64_Ehdr *)elf_raw_buffer;
    if ((ehdr->e_type != ET_EXEC && ehdr->e_type != ET_DYN) ||
        ehdr->e_machine != EM_X86_64) {
        out_image->is_valid = false;
    return false;
        }

        /* 1. Finn laveste og høyeste virt-adresse fra load-segmentene. */
        uint64_t min_vaddr = 0xFFFFFFFFFFFFFFFFULL;
        uint64_t max_vaddr = 0;

        const Elf64_Phdr *phdrs = (const Elf64_Phdr *)(elf_raw_buffer + ehdr->e_phoff);
        for (uint32_t i = 0; i < ehdr->e_phnum; ++i) {
            if (phdrs[i].p_type == PT_LOAD) {
                if (phdrs[i].p_vaddr < min_vaddr)
                    min_vaddr = phdrs[i].p_vaddr;
                uint64_t seg_end = phdrs[i].p_vaddr + phdrs[i].p_memsz;
                if (seg_end > max_vaddr)
                    max_vaddr = seg_end;
            }
        }

        if (min_vaddr >= max_vaddr) {
            out_image->is_valid = false;
            return false;
        }

        /* 2. Fyll ut grunn-informasjon i `out_image`. */
        out_image->raw_buffer        = (uint8_t *)elf_raw_buffer;
        out_image->raw_buffer_pages  = buffer_pages;
        out_image->link_base         = min_vaddr;
        out_image->entry_offset      = ehdr->e_entry - min_vaddr;
        out_image->total_mem_size    = max_vaddr - min_vaddr;
        out_image->segment_count     = 0;
        out_image->rel_section_count = 0;
        out_image->dynsym_offset     = 0;
        out_image->dynsym_size       = 0;
        out_image->is_valid          = false;
        out_image->format            = BINFMT_ELF64;
        out_image->abi =             BINFMT_ABI_SYSV;

        /* 3. Kartlegg alle load-segmenter relativt til `min_vaddr`. */
        for (uint32_t i = 0; i < ehdr->e_phnum; ++i) {
            if (phdrs[i].p_type != PT_LOAD)
                continue;

            if (out_image->segment_count >= MAX_ELF_SEGMENTS) {
                out_image->is_valid = false;
                return false;
            }

            uint32_t idx = out_image->segment_count++;
            out_image->segments[idx].file_offset    = phdrs[i].p_offset;
            out_image->segments[idx].relative_vaddr = phdrs[i].p_vaddr - min_vaddr;
            out_image->segments[idx].file_size      = phdrs[i].p_filesz;
            out_image->segments[idx].mem_size       = phdrs[i].p_memsz;
        }

        /* 4. Finn ALLE SHT_RELA / SHT_REL-seksjoner og SHT_DYNSYM. */
        if (ehdr->e_shoff && ehdr->e_shnum) {
            const Elf64_Shdr *shdrs = (const Elf64_Shdr *)(elf_raw_buffer + ehdr->e_shoff);
            for (uint32_t i = 0; i < ehdr->e_shnum; ++i) {
                if (shdrs[i].sh_type == SHT_RELA || shdrs[i].sh_type == SHT_REL) {
                    if (out_image->rel_section_count < MAX_ELF_REL_SECTIONS) {
                        uint32_t ridx = out_image->rel_section_count++;
                        out_image->rel_sections[ridx].offset = shdrs[i].sh_offset;
                        out_image->rel_sections[ridx].size   = shdrs[i].sh_size;
                        out_image->rel_sections[ridx].type   = shdrs[i].sh_type;
                    }
                }
                else if (shdrs[i].sh_type == SHT_DYNSYM && out_image->dynsym_offset == 0) {
                    out_image->dynsym_offset = shdrs[i].sh_offset;
                    out_image->dynsym_size   = shdrs[i].sh_size;
                }
            }
        }

        out_image->is_valid = true;
        return true;
}
