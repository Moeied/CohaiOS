/* =======================================================================
 * FILE: Kernel/Process/scheduler.c (DEL 1/4)
 * DESCRIPTION: Hel-dynamisk og asynkron 64-bit Ring 0 / brukerland Scheduler.
 *              Støtter delt CR3 for privilegerte systemprosesser (DESKTOP.ELF)
 *              og isolert CR3 per brukerland-prosess.
 * ======================================================================= */
#include "scheduler.h"
#include "memory_manager.h"
#include "process.h"
#include "binfmt_elf.h"
#include "binfmt_pe.h"
#include "draw.h"

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define THREAD_STATE_FREE    0
#define THREAD_STATE_READY   1
#define THREAD_STATE_RUNNING 2

/* x86_64 ELF relokasjonskoder */
#define R_X86_64_NONE        0
#define R_X86_64_64          1
#define R_X86_64_PC32        2
#define R_X86_64_GOT32       3
#define R_X86_64_PLT32       4
#define R_X86_64_GLOB_DAT    6
#define R_X86_64_JUMP_SLOT   7
#define R_X86_64_RELATIVE    8
#define R_X86_64_32          10
#define R_X86_64_32S         11

#define SHT_RELA             4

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

typedef void (*thread_entry_fn_t)(void);

typedef struct tcb_node {
    uint64_t         rsp;                 /* Lagret 64-bit stack-pointer */
    uint64_t         vstack_bottom;       /* Laveste lovlige adresse */
    uint64_t         vstack_top;          /* Starten på stakken (toppen) */
    uint32_t         state;               /* Trådens tilstand */
    uint32_t         pid;                 /* Prosess-ID */
    uint64_t         cr3;                 /* Sidekatalog (64-bit PML4 CR3) */
    struct tcb_node* next;                /* Neste tråd i den sirkulære ringen */
} tcb_node_t;

volatile bool     scheduler_ready     = false;
volatile uint64_t scheduler_neste_cr3 = 0;
static tcb_node_t* thread_list_head   = NULL;
static tcb_node_t* current_thread     = NULL;

extern uint64_t vmm_alloker_sammenhengende_sider(uint64_t antall_sider);
extern void     vmm_frigjor_sammenhengende_sider(uint64_t start_addr, uint64_t antall_sider);
extern void     vga_backbuffer_flush(void);

extern uint64_t vmm_opprett_adresserom(void);
extern bool     vmm_alloker_sider_i_adresserom(uint64_t cr3, uint64_t vaddr, uint64_t sider, uint64_t flags);
extern void     vmm_frigjor_adresserom(uint64_t cr3);
extern uint64_t vmm_virtuell_til_fysisk(uint64_t cr3, uint64_t vaddr);
extern uint64_t vmm_hent_user_base_vaddr(void);
extern uint64_t vmm_hent_user_stack_base_vaddr(void);

uint64_t scheduler_hent_gjeldende_vstack_bottom(void) {
    return current_thread ? current_thread->vstack_bottom : 0;
}

void scheduler_oppdater_gjeldende_vstack_bottom(uint64_t ny_bunn) {
    if (current_thread) current_thread->vstack_bottom = ny_bunn;
}

void kjerne_dummy_task(void) {
    while (1) {
        asm volatile("sti; hlt");
    }
}
/* =======================================================================
 * FILE: Kernel/Process/scheduler.c (DEL 2/4)
 * DESCRIPTION: Initiering av scheduler og asynkron 64-bit context-switcher.
 * ======================================================================= */

int init_scheduler_core(void) {
    thread_list_head    = NULL;
    current_thread      = NULL;
    scheduler_ready     = false;
    scheduler_neste_cr3 = 0;

    tcb_node_t* t0 = (tcb_node_t*)memory_manager_allocate(sizeof(tcb_node_t));
    if (!t0) return 0;

    uint64_t kjerne_cr3;
    asm volatile("mov %%cr3, %0" : "=r"(kjerne_cr3));

    t0->state         = THREAD_STATE_RUNNING;
    t0->pid           = 0;
    t0->rsp           = 0;
    t0->vstack_bottom = 0;
    t0->vstack_top    = 0;
    t0->cr3           = kjerne_cr3;
    t0->next          = t0;

    thread_list_head    = t0;
    current_thread      = t0;
    scheduler_neste_cr3 = kjerne_cr3;

    if (!scheduler_opprett_kjerne_traad(3, kjerne_dummy_task)) {
        return 0;
    }

    scheduler_ready = true;
    return 1;
}

uint64_t schedule(uint64_t current_rsp) {
    if (!scheduler_ready || !current_thread || !thread_list_head) {
        return current_rsp;
    }

    current_thread->rsp = current_rsp;

    if (current_thread->state == THREAD_STATE_RUNNING) {
        current_thread->state = THREAD_STATE_READY;
    }

    tcb_node_t* next_thread = current_thread->next;
    while (next_thread->state != THREAD_STATE_READY &&
        next_thread->state != THREAD_STATE_RUNNING) {
        next_thread = next_thread->next;
        }

        current_thread = next_thread;
    current_thread->state = THREAD_STATE_RUNNING;

    /* Oppdater rsp0 i 64-bits 16-byte TSS-descriptoren */
    if (current_thread->vstack_top != 0) {
        uint16_t tss_selector = 0;
        struct { uint16_t limit; uint64_t base; } __attribute__((packed)) gdtr;

        asm volatile("str %0" : "=r"(tss_selector));
        asm volatile("sgdt %0" : "=m"(gdtr));

        if (tss_selector && gdtr.base) {
            uint64_t* tss_desc = (uint64_t*)(uintptr_t)(gdtr.base + (tss_selector & 0xFFF8));
            uint64_t low  = tss_desc[0];
            uint64_t high = tss_desc[1];

            uint64_t base_low  = (low >> 16) & 0xFFFFULL;
            uint64_t base_mid  = (low >> 32) & 0xFFULL;
            uint64_t base_high = (low >> 56) & 0xFFULL;
            uint64_t base_top  = high & 0xFFFFFFFFULL;

            uint64_t tss_base = base_low | (base_mid << 16) | (base_high << 24) | (base_top << 32);

            if (tss_base) {
                uint64_t* tss_rsp0_ptr = (uint64_t*)(uintptr_t)(tss_base + 4ULL);
                *tss_rsp0_ptr = current_thread->vstack_top;
            }
        }
    }

    scheduler_neste_cr3 = current_thread->cr3;
    return current_thread->rsp;
}
/* =======================================================================
 * FILE: Kernel/Process/scheduler.c (DEL 3/4)
 * DESCRIPTION: Trådopprettelse for Ring 0 (delt CR3) og brukerland (egen CR3).
 * ======================================================================= */

int scheduler_opprett_kjerne_traad(uint32_t thread_id, thread_entry_fn_t entry_point) {
    tcb_node_t* ny_traad = (tcb_node_t*)memory_manager_allocate(sizeof(tcb_node_t));
    if (!ny_traad) return 0;

    uint64_t kjerne_cr3;
    asm volatile("mov %%cr3, %0" : "=r"(kjerne_cr3));

    uint64_t total_pages = 33ULL;
    void* raw_virt = vmm_alloker_virtuelle_sider(total_pages);
    if (!raw_virt) {
        memory_manager_free(ny_traad);
        return 0;
    }

    vmm_frigjor_virtuelle_sider(raw_virt, 1ULL);

    uint64_t stack_bottom = (uint64_t)(uintptr_t)raw_virt + PAGE_SIZE;
    uint64_t stack_top    = (uint64_t)(uintptr_t)raw_virt + (total_pages * PAGE_SIZE);

    ny_traad->state         = THREAD_STATE_READY;
    ny_traad->pid           = thread_id;
    ny_traad->cr3           = kjerne_cr3;
    ny_traad->vstack_bottom = stack_bottom;
    ny_traad->vstack_top    = stack_top;

    uint64_t safe_initial_top = (ny_traad->vstack_top - 32ULL) & ~0x0FULL;
    thread_context_t* frame   = (thread_context_t*)(uintptr_t)(safe_initial_top - sizeof(thread_context_t));

    frame->ss         = 0x10;
    frame->rsp        = safe_initial_top;
    frame->rflags     = 0x0000000000000202ULL;
    frame->cs         = 0x08;
    frame->rip        = (uint64_t)(uintptr_t)entry_point;
    frame->error_code = 0;

    frame->rax = frame->rbx = frame->rcx = frame->rdx = 0;
    frame->rsi = frame->rdi = frame->rbp = 0;
    frame->r8  = frame->r9  = frame->r10 = frame->r11 = 0;
    frame->r12 = frame->r13 = frame->r14 = frame->r15 = 0;

    ny_traad->rsp = (uint64_t)(uintptr_t)frame;

    ny_traad->next         = thread_list_head->next;
    thread_list_head->next = ny_traad;

    return 1;
}

static int scheduler_opprett_prosess_traad(uint32_t pid, uint64_t prosess_cr3, thread_entry_fn_t entry_point) {
    tcb_node_t* ny_traad = (tcb_node_t*)memory_manager_allocate(sizeof(tcb_node_t));
    if (!ny_traad) return 0;

    uint64_t stack_region_base = vmm_hent_user_stack_base_vaddr();
    uint64_t stack_top         = stack_region_base + (4ULL * 1024ULL * 1024ULL);
    uint64_t stack_bottom      = stack_top - (5ULL * PAGE_SIZE);

    if (!vmm_alloker_sider_i_adresserom(prosess_cr3, stack_bottom, 5ULL, KERNEL_PAGE_FLAGS)) {
        memory_manager_free(ny_traad);
        return 0;
    }

    ny_traad->state         = THREAD_STATE_READY;
    ny_traad->pid           = pid;
    ny_traad->cr3           = prosess_cr3;
    ny_traad->vstack_bottom = stack_bottom;
    ny_traad->vstack_top    = stack_top;

    uint64_t safe_initial_top = ((stack_top - 32ULL) & ~0x0FULL) - 8ULL;
    uint64_t frame_vaddr      = safe_initial_top - sizeof(thread_context_t);
    uint64_t frame_phys       = vmm_virtuell_til_fysisk(prosess_cr3, frame_vaddr);
    if (frame_phys == 0) {
        memory_manager_free(ny_traad);
        return 0;
    }

    thread_context_t* frame = (thread_context_t*)(uintptr_t)frame_phys;
    frame->ss         = 0x10;
    frame->rsp        = safe_initial_top;
    frame->rflags     = 0x0000000000000202ULL;
    frame->cs         = 0x08;
    frame->rip        = (uint64_t)(uintptr_t)entry_point;
    frame->error_code = 0;

    frame->rax = frame->rbx = frame->rcx = frame->rdx = 0;
    frame->rsi = frame->rdi = frame->rbp = 0;
    frame->r8  = frame->r9  = frame->r10 = frame->r11 = 0;
    frame->r12 = frame->r13 = frame->r14 = frame->r15 = 0;

    ny_traad->rsp = frame_vaddr;

    ny_traad->next         = thread_list_head->next;
    thread_list_head->next = ny_traad;

    return 1;
}
/* =======================================================================
 * FILE: Kernel/Process/scheduler.c (DEL 4/4)
 * DESCRIPTION: ELF64-relokering, programoppstart og prosesskontroll.
 * ======================================================================= */

static void scheduler_reloker_elf(elf_parsed_image_t *image,
                                  uint64_t target_cr3,
                                  uint64_t base_address,
                                  bool use_phys_lookup)
{
    Elf64_Sym_Entry *syms = (image->dynsym_offset)
    ? (Elf64_Sym_Entry *)(image->raw_buffer + image->dynsym_offset)
    : NULL;

    for (uint32_t s = 0; s < image->rel_section_count; ++s) {
        uint64_t rel_off  = image->rel_sections[s].offset;
        uint64_t rel_size = image->rel_sections[s].size;
        if (!rel_off || !rel_size || image->rel_sections[s].type != SHT_RELA) continue;

        Elf64_Rela_Entry *rels = (Elf64_Rela_Entry *)(image->raw_buffer + rel_off);
        uint64_t rel_count = rel_size / sizeof(Elf64_Rela_Entry);

        for (uint64_t j = 0; j < rel_count; ++j) {
            uint32_t type    = (uint32_t)(rels[j].r_info & 0xFFFFFFFFULL);
            uint32_t sym_idx = (uint32_t)(rels[j].r_info >> 32);
            int64_t  addend  = rels[j].r_addend;

            uint64_t target_vaddr = base_address + (rels[j].r_offset - image->link_base);
            uint64_t write_addr   = use_phys_lookup
            ? vmm_virtuell_til_fysisk(target_cr3, target_vaddr)
            : target_vaddr;

            if (write_addr == 0) continue;

            uint64_t sym_val = 0;
            if (syms && sym_idx > 0) {
                sym_val = syms[sym_idx].st_value;
                if (sym_val >= image->link_base &&
                    sym_val < (image->link_base + image->total_mem_size)) {
                    sym_val = (sym_val - image->link_base) + base_address;
                    }
            }

            switch (type) {
                case R_X86_64_RELATIVE:
                    *(uint64_t *)(uintptr_t)write_addr = (uint64_t)((int64_t)(base_address - image->link_base) + addend);
                    break;
                case R_X86_64_GLOB_DAT:
                    *(uint64_t *)(uintptr_t)write_addr = sym_val;
                    break;
                case R_X86_64_JUMP_SLOT:
                    *(uint64_t *)(uintptr_t)write_addr = (sym_val != 0)
                    ? sym_val
                    : (uint64_t)((int64_t)(base_address - image->link_base) + addend);
                    break;
                case R_X86_64_64:
                    *(uint64_t *)(uintptr_t)write_addr = (uint64_t)((int64_t)sym_val + addend);
                    break;
                case R_X86_64_PC32:
                case R_X86_64_PLT32:
                    *(uint32_t *)(uintptr_t)write_addr = (uint32_t)((int64_t)sym_val + addend - (int64_t)target_vaddr);
                    break;
                case R_X86_64_32:
                case R_X86_64_32S:
                    *(uint32_t *)(uintptr_t)write_addr = (uint32_t)((int64_t)sym_val + addend);
                    break;
                default:
                    break;
            }
        }
    }
}

static bool sched_str_er_lik(const char* a, const char* b) {
    if (!a || !b) return false;
    while (*a && (*a == *b)) { a++; b++; }
    return *a == *b;
}

bool scheduler_start_elf_program(elf_parsed_image_t *image, app_launch_context_t *ctx) {
    if (!image || !image->is_valid || !ctx) return false;

    uint64_t program_pages = (image->total_mem_size + PAGE_SIZE - 1ULL) / PAGE_SIZE;

    if (ctx->is_privileged && sched_str_er_lik(ctx->ren_filnavn, "DESKTOP.ELF")) {
        void* virt_base = vmm_alloker_virtuelle_sider(program_pages);
        if (!virt_base) return false;

        uint64_t base_address = (uint64_t)(uintptr_t)virt_base;

        for (uint32_t i = 0; i < image->segment_count; ++i) {
            uint8_t *dest = (uint8_t *)(uintptr_t)(base_address + image->segments[i].relative_vaddr);
            const uint8_t *src = image->raw_buffer + image->segments[i].file_offset;

            for (uint64_t b = 0; b < image->segments[i].file_size; ++b) dest[b] = src[b];
            for (uint64_t b = image->segments[i].file_size; b < image->segments[i].mem_size; ++b) dest[b] = 0;
        }

        if (image->format == BINFMT_ELF64) {
            scheduler_reloker_elf(image, 0, base_address, false);
        } else if (image->format == BINFMT_PE32PLUS) {
            if (!pe_reloker_og_koble_imports(image, 0, base_address, false)) {
                vmm_frigjor_virtuelle_sider(virt_base, program_pages);
                return false;
            }
        }

        uint32_t pid = process_register_new(ctx->thread_slot,
                                            ctx->full_sokesti,
                                            true,
                                            ctx->delt_bro_kjerne_ptr);
        if (pid == 0) {
            vmm_frigjor_virtuelle_sider(virt_base, program_pages);
            return false;
        }

        ctx->pid      = pid;
        ctx->user_rip = base_address + image->entry_offset;

        if (!scheduler_opprett_kjerne_traad(pid, (thread_entry_fn_t)(uintptr_t)ctx->user_rip)) {
            process_unregister_by_pid(pid);
            vmm_frigjor_virtuelle_sider(virt_base, program_pages);
            return false;
        }

        return true;
    }

    uint64_t app_cr3 = vmm_opprett_adresserom();
    if (app_cr3 == 0) return false;

    uint64_t base_address = vmm_hent_user_base_vaddr();
    if (base_address == 0 ||
        !vmm_alloker_sider_i_adresserom(app_cr3, base_address, program_pages, KERNEL_PAGE_FLAGS)) {
        vmm_frigjor_adresserom(app_cr3);
    return false;
        }

        for (uint32_t i = 0; i < image->segment_count; ++i) {
            const uint8_t *src = image->raw_buffer + image->segments[i].file_offset;
            uint64_t seg_vbase = base_address + image->segments[i].relative_vaddr;

            for (uint64_t b = 0; b < image->segments[i].file_size; ++b) {
                uint64_t phys = vmm_virtuell_til_fysisk(app_cr3, seg_vbase + b);
                *(uint8_t *)(uintptr_t)phys = src[b];
            }
            for (uint64_t b = image->segments[i].file_size; b < image->segments[i].mem_size; ++b) {
                uint64_t phys = vmm_virtuell_til_fysisk(app_cr3, seg_vbase + b);
                *(uint8_t *)(uintptr_t)phys = 0;
            }
        }

        uint32_t pid = process_register_new(ctx->thread_slot,
                                            ctx->full_sokesti,
                                            ctx->is_privileged,
                                            ctx->delt_bro_kjerne_ptr);
        if (pid == 0) {
            vmm_frigjor_adresserom(app_cr3);
            return false;
        }

        if (image->format == BINFMT_ELF64) {
            scheduler_reloker_elf(image, app_cr3, base_address, true);
        } else if (image->format == BINFMT_PE32PLUS) {
            if (!pe_reloker_og_koble_imports(image, app_cr3, base_address, true)) {
                process_unregister_by_pid(pid);
                vmm_frigjor_adresserom(app_cr3);
                return false;
            }
        }

        ctx->pid        = pid;
        ctx->bruker_cr3 = app_cr3;
        ctx->user_rip   = base_address + image->entry_offset;

        if (!scheduler_opprett_prosess_traad(pid, app_cr3, (thread_entry_fn_t)(uintptr_t)ctx->user_rip)) {
            process_unregister_by_pid(pid);
            vmm_frigjor_adresserom(app_cr3);
            return false;
        }

        return true;
}

uint32_t scheduler_get_current_pid(void) {
    return current_thread ? current_thread->pid : 0;
}

uint64_t scheduler_get_current_thread_cr3(void) {
    return current_thread ? current_thread->cr3 : 0;
}

volatile uint32_t kjerne_pending_kill_pid = 0;

void lanser_bruker_traad(uint64_t e, uint64_t s, uint64_t c, uint32_t p, void* b) {
    (void)e; (void)s; (void)c; (void)p; (void)b;
}

uint64_t scheduler_get_kernel_cr3(void) {
    extern uint64_t* global_kernel_pml4;
    return (uint64_t)(uintptr_t)global_kernel_pml4;
}

void scheduler_set_current_thread_state(uint32_t s) {
    if (current_thread) current_thread->state = s;
}

void scheduler_wake_thread_by_pid(uint32_t p) {
    if (!thread_list_head || p == 0) return;
    tcb_node_t* curr = thread_list_head;
    do {
        if (curr->pid == p && curr->state != THREAD_STATE_FREE) {
            curr->state = THREAD_STATE_READY;
            break;
        }
        curr = curr->next;
    } while (curr != thread_list_head);
}

void scheduler_kill_thread_by_pid(uint32_t target_pid) {
    if (!thread_list_head || target_pid <= 1) return;

    tcb_node_t* prev = thread_list_head;
    tcb_node_t* curr = thread_list_head->next;

    while (curr != thread_list_head) {
        if (curr->pid == target_pid) {
            prev->next = curr->next;
            if (curr->cr3 != 0 && curr->cr3 != scheduler_get_kernel_cr3()) {
                vmm_frigjor_adresserom(curr->cr3);
            }
            memory_manager_free(curr);
            return;
        }
        prev = curr;
        curr = curr->next;
    }
}
