/* =======================================================================
 * FILE: Kernel/Include/memory_manager.h
 * DESCRIPTION: Unified 64-bit Memory Management Subsystem Interface for CohaiOS.
 * ======================================================================= */
#ifndef MEMORY_MANAGER_H
#define MEMORY_MANAGER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define PAGE_SIZE               4096ULL
#define BITS_PER_BYTE           8ULL

/* --- Ring 0 Heap Node Data Structure (8-byte aligned for 64-bit) --- */
typedef struct block_header {
    uint64_t size;
    bool     is_free;
    struct block_header* next;
} __attribute__((packed)) block_header_t;

/* MMU Architectural Page Flags (64-bit) */
#define PAGE_FLAG_PRESENT       (1ULL << 0)
#define PAGE_FLAG_WRITABLE      (1ULL << 1)
#define PAGE_FLAG_USER          (1ULL << 2)
#define PAGE_FLAG_HUGE          (1ULL << 7)

/* Architectural Context Map */
#define KERNEL_PAGE_FLAGS       (PAGE_FLAG_PRESENT | PAGE_FLAG_WRITABLE)
#define USER_PAGE_FLAGS         (PAGE_FLAG_PRESENT | PAGE_FLAG_WRITABLE | PAGE_FLAG_USER)

/* Forward declaration for app context bounds (64-bit) */
typedef struct app_launch_context {
    const char* full_sokesti;
    const char* ren_filnavn;
    const char* vindustittel;
    uint32_t    thread_slot;
    uint64_t    bruker_cr3;
    uint64_t    user_rip;
    uint64_t    user_rsp;
    void*       delt_bro_kjerne_ptr;
    uint64_t    delt_bro_bruker_virtuell;
    uint32_t    pid;
    bool        is_privileged;
} app_launch_context_t;

/* --- Core Initialization Execution Routines --- */
int init_memory_manager_dynamic(uint64_t backbuffer_bytes_needed);
void memory_manager_sett_bios_grense(uint64_t total_bytes);
uint64_t hent_kjerne_reserverte_sider(void);
uint64_t hent_kjerne_slutt_adresse(void);
int init_gdt_tss(void);

/* --- Physical Memory Manager (PMM) Interface --- */
uint64_t pmm_alloc_page(void);
void pmm_free_page(uint64_t page_physical_address);
uint64_t memory_manager_get_used_memory(void);
uint64_t memory_manager_get_free_memory(void);

void bitmap_set(uint64_t page_index);
void bitmap_clear(uint64_t page_index);
int bitmap_test(uint64_t page_index);

/* --- Virtual Memory Manager (VMM) Interface --- */
uint64_t* vmm_create_structure(void);
bool heap_map_nye_sider(uint64_t start_vaddr, uint64_t antall_sider);

/* Low-level Assembler Gateways (64-bit) */
extern void init_paging_hardware(uint64_t pml4_phys);
extern void asm_vmm_map_page_til_kart(uint64_t virt, uint64_t phys_with_flags, uint64_t pml4_phys);

/* --- Ring 3 Isolation Address-space Primitives --- */
uint64_t vmm_opprett_adresserom(void);
bool vmm_map_bruker_side(uint64_t adresserom_cr3, uint64_t virtuell_adresse);
uint64_t vmm_virtuell_til_fysisk(uint64_t adresserom_cr3, uint64_t virtuell_adresse);
uint64_t vmm_alloker_bruker_side(uint64_t adresserom_cr3);
bool vmm_opprett_dynamisk_ipc_bro(app_launch_context_t* ctx);
uint64_t vmm_alloker_bruker_heap_blokk(uint64_t adresserom_cr3, uint64_t bytes);
void vmm_frigjor_bruker_heap_blokk(uint64_t adresserom_cr3, uint64_t bruker_virtuell_adresse);

/* --- Ring 0 Dynamic Heap Allocator Engine (malloc/free) --- */
void* memory_manager_allocate(uint64_t bytes);
void memory_manager_free(void *ptr);

void* vmm_alloker_virtuelle_sider(uint64_t antall_sider);
void vmm_frigjor_virtuelle_sider(void* start_vaddr, uint64_t antall_sider);

#endif /* MEMORY_MANAGER_H */
