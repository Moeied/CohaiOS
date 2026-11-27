/* =======================================================================
 * FILE: Kernel/Process/lib_loader.c
 * DESCRIPTION: Dynamisk, behovsstyrt 64-bit ELF-bibliotekslaster og register.
 *              Støtter ubegrenset antall biblioteker uten hardkodede stier.
 * ======================================================================= */
#include "lib_loader.h"
#include "binfmt_elf.h"
#include "memory_manager.h"
#include <stddef.h>

#define SHT_RELA            4
#define SHT_REL             9
#define SHF_ALLOC           0x2

/* x86_64 ELF relokasjonskoder */
#define R_X86_64_NONE       0
#define R_X86_64_64         1
#define R_X86_64_PC32       2
#define R_X86_64_GOT32      3
#define R_X86_64_PLT32      4
#define R_X86_64_GLOB_DAT   6
#define R_X86_64_JUMP_SLOT  7
#define R_X86_64_RELATIVE   8
#define R_X86_64_32         10
#define R_X86_64_32S        11

typedef struct {
    uint8_t  e_ident[16];
    uint16_t e_type;      uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;     uint64_t e_phoff;
    uint64_t e_shoff;     uint32_t e_flags;
    uint16_t e_ehsize;    uint16_t e_phentsize;
    uint16_t e_phnum;     uint16_t e_shentsize;
    uint16_t e_shnum;     uint16_t e_shstrndx;
} __attribute__((packed)) Elf64_Hdr_View;

typedef struct {
    uint32_t sh_name;     uint32_t sh_type;
    uint64_t sh_flags;    uint64_t sh_addr;
    uint64_t sh_offset;   uint64_t sh_size;
    uint32_t sh_link;     uint32_t sh_info;
    uint64_t sh_addralign;uint64_t sh_entsize;
} __attribute__((packed)) Elf64_Shdr_View;

typedef struct {
    uint64_t r_offset;
    uint64_t r_info;
    int64_t  r_addend;
} __attribute__((packed)) Elf64_Rela_Entry;

typedef struct {
    uint32_t st_name;
    uint8_t  st_info;
    uint8_t  st_other;
    uint16_t st_shndx;
    uint64_t st_value;
    uint64_t st_size;
} __attribute__((packed)) Elf64_Sym_Entry;

/* Dynamisk register-node for lastede biblioteker */
typedef struct loaded_lib_node {
    char                    navn[32];
    uint64_t                base_address;
    uint64_t                page_count;
    void*                   api_table;
    struct loaded_lib_node* next;
} loaded_lib_node_t;

static loaded_lib_node_t* lib_register_head = NULL;
static char lib_base_path[64] = "/LibSys/";

extern uint8_t* disk_read_program_pages(const char* filename, uint32_t* out_pages);
extern uint64_t vmm_alloker_sammenhengende_sider(uint64_t antall_sider);
extern void     vmm_frigjor_sammenhengende_sider(uint64_t start_addr, uint64_t antall_sider);

static bool lib_str_lik_icase(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = (*a >= 'a' && *a <= 'z') ? (*a - 32) : *a;
        char cb = (*b >= 'a' && *b <= 'z') ? (*b - 32) : *b;
        if (ca != cb) return false;
        a++; b++;
    }
    return *a == *b;
}

void lib_loader_sett_sokesti(const char* base_sti) {
    if (!base_sti || base_sti[0] == '\0') return;
    int i = 0;
    while (base_sti[i] != '\0' && i < 62) {
        lib_base_path[i] = base_sti[i];
        i++;
    }
    if (i > 0 && lib_base_path[i - 1] != '/') {
        lib_base_path[i++] = '/';
    }
    lib_base_path[i] = '\0';
}

static void lib_bygg_full_sti(const char* bib_navn, char* out_sti, int max_len) {
    int pos = 0;
    for (int i = 0; lib_base_path[i] != '\0' && pos < max_len - 6; i++) {
        out_sti[pos++] = lib_base_path[i];
    }
    for (int i = 0; bib_navn[i] != '\0' && pos < max_len - 6; i++) {
        char c = bib_navn[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        out_sti[pos++] = c;
    }
    const char* ext = ".ELF";
    for (int i = 0; ext[i] != '\0' && pos < max_len - 1; i++) {
        out_sti[pos++] = ext[i];
    }
    out_sti[pos] = '\0';
}

static void lib_utfor_relokeringer(elf_parsed_image_t* image, uint64_t base_address) {
    if (!image || !image->raw_buffer) return;

    Elf64_Hdr_View* ehdr = (Elf64_Hdr_View*)image->raw_buffer;
    if (ehdr->e_shoff == 0 || ehdr->e_shnum == 0) return;

    Elf64_Shdr_View* shdrs = (Elf64_Shdr_View*)(image->raw_buffer + ehdr->e_shoff);

    for (uint32_t s = 0; s < ehdr->e_shnum; s++) {
        if (shdrs[s].sh_type != SHT_RELA || shdrs[s].sh_size == 0) continue;

        uint32_t target_sec = shdrs[s].sh_info;
        if (target_sec != 0 && (target_sec >= ehdr->e_shnum || !(shdrs[target_sec].sh_flags & SHF_ALLOC))) {
            continue;
        }

        uint32_t sym_sec = shdrs[s].sh_link;
        Elf64_Sym_Entry* syms = (sym_sec > 0 && sym_sec < ehdr->e_shnum)
        ? (Elf64_Sym_Entry*)(image->raw_buffer + shdrs[sym_sec].sh_offset)
        : NULL;

        Elf64_Rela_Entry* rels = (Elf64_Rela_Entry*)(image->raw_buffer + shdrs[s].sh_offset);
        uint64_t rel_count = shdrs[s].sh_size / sizeof(Elf64_Rela_Entry);

        for (uint64_t j = 0; j < rel_count; j++) {
            uint32_t type    = (uint32_t)(rels[j].r_info & 0xFFFFFFFFULL);
            uint32_t sym_idx = (uint32_t)(rels[j].r_info >> 32);
            int64_t  addend  = rels[j].r_addend;

            uint64_t rel_offset  = rels[j].r_offset - image->link_base;
            uint64_t target_addr = base_address + rel_offset;

            uint64_t sym_val = 0;
            if (syms != NULL && sym_idx > 0) {
                sym_val = syms[sym_idx].st_value;
                if (sym_val >= image->link_base && sym_val < (image->link_base + image->total_mem_size)) {
                    sym_val = (sym_val - image->link_base) + base_address;
                }
            }

            switch (type) {
                case R_X86_64_RELATIVE:
                    *(uint64_t*)(uintptr_t)target_addr = (uint64_t)((int64_t)(base_address - image->link_base) + addend);
                    break;
                case R_X86_64_GLOB_DAT:
                case R_X86_64_JUMP_SLOT:
                    *(uint64_t*)(uintptr_t)target_addr = sym_val;
                    break;
                case R_X86_64_64:
                    *(uint64_t*)(uintptr_t)target_addr = (uint64_t)((int64_t)sym_val + addend);
                    break;
                case R_X86_64_PC32:
                case R_X86_64_PLT32:
                    *(uint32_t*)(uintptr_t)target_addr = (uint32_t)((int64_t)sym_val + addend - (int64_t)target_addr);
                    break;
                case R_X86_64_32:
                case R_X86_64_32S:
                    *(uint32_t*)(uintptr_t)target_addr = (uint32_t)((int64_t)sym_val + addend);
                    break;
                default:
                    break;
            }
        }
    }
}

void* lib_loader_hent_bibliotek(const char* bib_navn, uint32_t api_struct_size) {
    if (!bib_navn || bib_navn[0] == '\0' || api_struct_size == 0) return NULL;

    /* 1. Sjekk om biblioteket allerede er lastet i registeret (Singleton i RAM) */
    loaded_lib_node_t* curr = lib_register_head;
    while (curr != NULL) {
        if (lib_str_lik_icase(curr->navn, bib_navn)) {
            return curr->api_table;
        }
        curr = curr->next;
    }

    /* 2. Bygg filstien dynamisk (f.eks. "/LibSys/LIBMEM.ELF") */
    char full_sti[128];
    lib_bygg_full_sti(bib_navn, full_sti, sizeof(full_sti));

    /* 3. Les biblioteket fra disken */
    uint32_t raw_pages = 0;
    uint8_t* raw_bytes = disk_read_program_pages(full_sti, &raw_pages);
    if (!raw_bytes) return NULL;

    /* 4. Analyser ELF64-header og segmenter via binfmt_elf */
    elf_parsed_image_t image;
    if (!elf_analyser_buffer(raw_bytes, (uint64_t)raw_pages, &image)) {
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)raw_bytes, (uint64_t)raw_pages);
        return NULL;
    }

    /* 5. Alloker funksjonstabellen og register-noden på kjerneheapen */
    void* ny_api_tabell = memory_manager_allocate((uint64_t)api_struct_size);
    loaded_lib_node_t* ny_node = (loaded_lib_node_t*)memory_manager_allocate(sizeof(loaded_lib_node_t));
    if (!ny_api_tabell || !ny_node) {
        if (ny_api_tabell) memory_manager_free(ny_api_tabell);
        if (ny_node) memory_manager_free(ny_node);
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)raw_bytes, (uint64_t)raw_pages);
        return NULL;
    }

    uint8_t* rens = (uint8_t*)ny_api_tabell;
    for (uint32_t i = 0; i < api_struct_size; i++) rens[i] = 0;

    /* 6. Tildel permanente kjøresider for bibliotekets kode og data */
    uint64_t lib_pages = (image.total_mem_size + PAGE_SIZE - 1ULL) / PAGE_SIZE;
    uint64_t base_address = vmm_alloker_sammenhengende_sider(lib_pages);
    if (base_address == 0) {
        memory_manager_free(ny_api_tabell);
        memory_manager_free(ny_node);
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)raw_bytes, (uint64_t)raw_pages);
        return NULL;
    }

    for (uint32_t i = 0; i < image.segment_count; i++) {
        uint8_t* dest = (uint8_t*)(uintptr_t)(base_address + image.segments[i].relative_vaddr);
        uint8_t* src  = image.raw_buffer + image.segments[i].file_offset;

        for (uint64_t b = 0; b < image.segments[i].file_size; b++) dest[b] = src[b];
        for (uint64_t b = image.segments[i].file_size; b < image.segments[i].mem_size; b++) dest[b] = 0;
    }

    /* 7. Utfør 64-bit relokeringer og frigjør den midlertidige filbufferen */
    lib_utfor_relokeringer(&image, base_address);
    vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)raw_bytes, (uint64_t)raw_pages);

    /* 8. Kall bibliotekets init-funksjon direkte for å fylle ut API-tabellen */
    typedef bool (*lib_init_fn_t)(void*);
    lib_init_fn_t init_fn = (lib_init_fn_t)(uintptr_t)(base_address + image.entry_offset);

    if (!init_fn(ny_api_tabell)) {
        vmm_frigjor_sammenhengende_sider(base_address, lib_pages);
        memory_manager_free(ny_api_tabell);
        memory_manager_free(ny_node);
        return NULL;
    }

    /* 9. Registrer biblioteket i RAM for gjenbruk */
    int n = 0;
    while (bib_navn[n] != '\0' && n < 31) {
        ny_node->navn[n] = bib_navn[n];
        n++;
    }
    ny_node->navn[n]      = '\0';
    ny_node->base_address = base_address;
    ny_node->page_count   = lib_pages;
    ny_node->api_table    = ny_api_tabell;
    ny_node->next         = lib_register_head;
    lib_register_head     = ny_node;
    return ny_api_tabell;
}

bool lib_loader_avlast_bibliotek(const char* bib_navn) {
    if (!bib_navn || bib_navn[0] == '\0') return false;
    loaded_lib_node_t* prev = NULL;
    loaded_lib_node_t* curr = lib_register_head;

    while (curr != NULL) {
        if (lib_str_lik_icase(curr->navn, bib_navn)) {
            if (prev != NULL) prev->next = curr->next;
            else lib_register_head = curr->next;

            if (curr->base_address != 0 && curr->page_count > 0) {
                vmm_frigjor_sammenhengende_sider(curr->base_address, curr->page_count);
            }
            if (curr->api_table != NULL) {
                memory_manager_free(curr->api_table);
            }
            memory_manager_free(curr);
            return true;
        }
        prev = curr;
        curr = curr->next;
    }
    return false;
}
