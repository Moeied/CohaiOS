/* =======================================================================
 * FILE: Library/libdl.c
 * DESCRIPTION: Generisk brukerlands ELF64-laster og dynamisk relokator.
 *              Bruker utelukkende aktiv PID sitt minnerom (malloc/free)
 *              og read_file() - helt uten hardkoding eller CR3-kobling.
 * ======================================================================= */
#include "user_dl.h"
#include "user_fs.h"
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

extern void* malloc(size_t bytes);
extern void  free(void* ptr);

#define ELF_MAGIC0 0x7FU
#define ELF_MAGIC1 'E'
#define ELF_MAGIC2 'L'
#define ELF_MAGIC3 'F'

#define ELFCLASS64 2U
#define PT_LOAD    1U
#define SHT_SYMTAB 2U
#define SHT_RELA   4U
#define SHT_DYNSYM 11U

#define R_X86_64_NONE      0U
#define R_X86_64_64        1U
#define R_X86_64_GLOB_DAT  6U
#define R_X86_64_JUMP_SLOT 7U
#define R_X86_64_RELATIVE  8U

typedef struct {
    unsigned char e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} __attribute__((packed)) dl_elf64_ehdr_t;

typedef struct {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} __attribute__((packed)) dl_elf64_phdr_t;

typedef struct {
    uint32_t sh_name;
    uint32_t sh_type;
    uint64_t sh_flags;
    uint64_t sh_addr;
    uint64_t sh_offset;
    uint64_t sh_size;
    uint32_t sh_link;
    uint32_t sh_info;
    uint64_t sh_addralign;
    uint64_t sh_entsize;
} __attribute__((packed)) dl_elf64_shdr_t;

typedef struct {
    uint64_t r_offset;
    uint64_t r_info;
    int64_t  r_addend;
} __attribute__((packed)) dl_elf64_rela_t;

typedef struct {
    uint32_t st_name;
    unsigned char st_info;
    unsigned char st_other;
    uint16_t st_shndx;
    uint64_t st_value;
    uint64_t st_size;
} __attribute__((packed)) dl_elf64_sym_t;

typedef struct {
    void*    raw_alloc;
    uint8_t* image_base;
    void*    api_vtable;
} dl_module_handle_t;

typedef void* (*dl_module_entry_fn)(void* host_ctx);

#define MAX_DL_HANDLES 16U
static dl_module_handle_t g_dl_handles[MAX_DL_HANDLES];
static bool               g_dl_used[MAX_DL_HANDLES];

void* user_dl_open(const char* filepath, void* host_ctx) {
    if (!filepath || filepath[0] == '\0') return NULL;

    int slot = -1;
    for (uint32_t i = 0U; i < MAX_DL_HANDLES; i++) {
        if (!g_dl_used[i]) { slot = (int)i; break; }
    }
    if (slot < 0) return NULL;

    int32_t sz_res = ufs_file_size(filepath);
    if (sz_res < (int32_t)sizeof(dl_elf64_ehdr_t)) return NULL;
    uint32_t fsize = (uint32_t)sz_res;

    uint8_t* raw = (uint8_t*)malloc(fsize);
    if (!raw) return NULL;
    if (ufs_read_file(filepath, raw, fsize) <= 0) {
        free(raw);
        return NULL;
    }

    const dl_elf64_ehdr_t* eh = (const dl_elf64_ehdr_t*)raw;
    if (eh->e_ident[0] != ELF_MAGIC0 || eh->e_ident[1] != ELF_MAGIC1 ||
        eh->e_ident[2] != ELF_MAGIC2 || eh->e_ident[3] != ELF_MAGIC3 ||
        eh->e_ident[4] != ELFCLASS64) {
        free(raw);
        return NULL;
    }

    uint64_t min_vaddr = ~0ULL;
    uint64_t max_vaddr = 0ULL;
    bool has_load = false;

    for (uint16_t i = 0U; i < eh->e_phnum; i++) {
        uint64_t off = eh->e_phoff + ((uint64_t)i * eh->e_phentsize);
        if (off + sizeof(dl_elf64_phdr_t) > fsize) { free(raw); return NULL; }
        const dl_elf64_phdr_t* ph = (const dl_elf64_phdr_t*)(raw + off);
        if (ph->p_type == PT_LOAD && ph->p_memsz > 0ULL) {
            has_load = true;
            if (ph->p_vaddr < min_vaddr) min_vaddr = ph->p_vaddr;
            if (ph->p_vaddr + ph->p_memsz > max_vaddr) max_vaddr = ph->p_vaddr + ph->p_memsz;
        }
    }

    if (!has_load || max_vaddr <= min_vaddr) {
        free(raw);
        return NULL;
    }

    uint64_t span = max_vaddr - min_vaddr;
    uint8_t* alloc_buf = (uint8_t*)malloc((size_t)(span + 4096ULL));
    if (!alloc_buf) {
        free(raw);
        return NULL;
    }

    uintptr_t aligned = ((uintptr_t)alloc_buf + 4095ULL) & ~(uintptr_t)4095ULL;
    uint8_t* img = (uint8_t*)aligned;
    for (uint64_t z = 0ULL; z < span; z++) img[z] = 0U;

    uint64_t load_bias = (uint64_t)(uintptr_t)img - min_vaddr;

    for (uint16_t i = 0U; i < eh->e_phnum; i++) {
        uint64_t off = eh->e_phoff + ((uint64_t)i * eh->e_phentsize);
        const dl_elf64_phdr_t* ph = (const dl_elf64_phdr_t*)(raw + off);
        if (ph->p_type == PT_LOAD && ph->p_memsz > 0ULL) {
            if (ph->p_offset + ph->p_filesz > fsize) {
                free(alloc_buf);
                free(raw);
                return NULL;
            }
            uint8_t* dst = (uint8_t*)(uintptr_t)(load_bias + ph->p_vaddr);
            const uint8_t* src = raw + ph->p_offset;
            for (uint64_t b = 0ULL; b < ph->p_filesz; b++) dst[b] = src[b];
        }
    }

    /* Utfør ELF64 RELA-relokeringer */
    if (eh->e_shoff > 0ULL && eh->e_shnum > 0U) {
        for (uint16_t s = 0U; s < eh->e_shnum; s++) {
            uint64_t sh_off = eh->e_shoff + ((uint64_t)s * eh->e_shentsize);
            if (sh_off + sizeof(dl_elf64_shdr_t) > fsize) break;
            const dl_elf64_shdr_t* sh = (const dl_elf64_shdr_t*)(raw + sh_off);
            if (sh->sh_type != SHT_RELA || sh->sh_size == 0ULL) continue;
            if (sh->sh_offset + sh->sh_size > fsize) continue;

            const dl_elf64_sym_t* symtab = NULL;
            uint64_t sym_count = 0ULL;
            if (sh->sh_link < eh->e_shnum) {
                uint64_t l_off = eh->e_shoff + ((uint64_t)sh->sh_link * eh->e_shentsize);
                const dl_elf64_shdr_t* lsh = (const dl_elf64_shdr_t*)(raw + l_off);
                if ((lsh->sh_type == SHT_SYMTAB || lsh->sh_type == SHT_DYNSYM) &&
                    lsh->sh_offset + lsh->sh_size <= fsize && lsh->sh_entsize > 0ULL) {
                    symtab = (const dl_elf64_sym_t*)(raw + lsh->sh_offset);
                    sym_count = lsh->sh_size / lsh->sh_entsize;
                }
            }

            const dl_elf64_rela_t* rels = (const dl_elf64_rela_t*)(raw + sh->sh_offset);
            uint64_t count = sh->sh_size / sizeof(dl_elf64_rela_t);
            for (uint64_t r = 0ULL; r < count; r++) {
                uint32_t rtype = (uint32_t)(rels[r].r_info & 0xFFFFFFFFULL);
                uint32_t sym_idx = (uint32_t)(rels[r].r_info >> 32);
                uint64_t target_vaddr = load_bias + rels[r].r_offset;
                if (target_vaddr < (uint64_t)(uintptr_t)img ||
                    target_vaddr + 8ULL > (uint64_t)(uintptr_t)img + span) {
                    continue;
                }

                uint64_t sym_val = 0ULL;
                if (symtab != NULL && sym_idx > 0U && sym_idx < sym_count && symtab[sym_idx].st_value != 0ULL) {
                    sym_val = load_bias + symtab[sym_idx].st_value;
                }

                uint64_t* patch = (uint64_t*)(uintptr_t)target_vaddr;
                if (rtype == R_X86_64_RELATIVE) {
                    *patch = (uint64_t)((int64_t)load_bias + rels[r].r_addend);
                } else if (rtype == R_X86_64_JUMP_SLOT && sym_val == 0ULL) {
                    *patch = load_bias + *patch;
                } else if (rtype == R_X86_64_JUMP_SLOT && sym_val == 0ULL) {
                    *patch = load_bias + *patch;
                } else if (rtype == R_X86_64_64 || rtype == R_X86_64_GLOB_DAT || rtype == R_X86_64_JUMP_SLOT) {
                    *patch = (uint64_t)((int64_t)sym_val + rels[r].r_addend);
                }
            }
        }
    }

    uint64_t entry_addr = load_bias + eh->e_entry;
    free(raw);

    dl_module_entry_fn entry_fn = (dl_module_entry_fn)(uintptr_t)entry_addr;
    void* api = entry_fn(host_ctx);
    if (!api) {
        free(alloc_buf);
        return NULL;
    }

    g_dl_used[slot] = true;
    g_dl_handles[slot].raw_alloc  = alloc_buf;
    g_dl_handles[slot].image_base = img;
    g_dl_handles[slot].api_vtable = api;
    return api;
}

void user_dl_close(void* api_ptr) {
    if (!api_ptr) return;
    for (uint32_t i = 0U; i < MAX_DL_HANDLES; i++) {
        if (g_dl_used[i] && g_dl_handles[i].api_vtable == api_ptr) {
            if (g_dl_handles[i].raw_alloc) free(g_dl_handles[i].raw_alloc);
            g_dl_handles[i].raw_alloc  = NULL;
            g_dl_handles[i].image_base = NULL;
            g_dl_handles[i].api_vtable = NULL;
            g_dl_used[i] = false;
            return;
        }
    }
}
