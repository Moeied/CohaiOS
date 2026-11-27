/* =======================================================================
 * FILE: Kernel/Memory/pmm.c
 * DESCRIPTION: 64-bit Physical Memory Manager (PMM) tracking frames via Bitmap.
 * ======================================================================= */
#include "memory_manager.h"

extern uint64_t KERNEL_SIZE_SECTORS;
extern uint32_t bios_total_ram_bytes;

uint8_t  *pmm_bitmap = 0;
uint64_t totalt_ram_sider = 0;
uint8_t  *kernel_heap_start = 0;
uint8_t  *kernel_heap_ptr = 0;
uint8_t  *kernel_heap_end = 0;
uint64_t active_kernel_allocations = 0;

void memory_manager_sett_bios_grense(uint64_t total_bytes) {
    totalt_ram_sider = total_bytes / PAGE_SIZE;
}

void bitmap_set(uint64_t page_index) {
    if (page_index >= totalt_ram_sider) return;
    pmm_bitmap[page_index / BITS_PER_BYTE] |= (uint8_t)(1U << (page_index % BITS_PER_BYTE));
}

void bitmap_clear(uint64_t page_index) {
    if (page_index >= totalt_ram_sider) return;
    pmm_bitmap[page_index / BITS_PER_BYTE] &= (uint8_t)~(1U << (page_index % BITS_PER_BYTE));
}

int bitmap_test(uint64_t page_index) {
    if (page_index >= totalt_ram_sider) return 1;
    return (pmm_bitmap[page_index / BITS_PER_BYTE] & (1U << (page_index % BITS_PER_BYTE))) != 0;
}

uint64_t hent_kjerne_slutt_adresse(void) {
    return (uint64_t)(uintptr_t)&KERNEL_SIZE_SECTORS * 512ULL;
}

uint64_t pmm_alloc_page(void) {
    uint64_t start_side = hent_kjerne_reserverte_sider();

    for (uint64_t i = start_side; i < totalt_ram_sider; i++) {
        if (!bitmap_test(i)) {
            bitmap_set(i);
            uint64_t phys = i * PAGE_SIZE;

            extern uint64_t* global_kernel_pml4;
            if (global_kernel_pml4 != NULL) {
                asm_vmm_map_page_til_kart(phys, phys | KERNEL_PAGE_FLAGS, (uint64_t)(uintptr_t)global_kernel_pml4);
            }

            return phys;
        }
    }
    return 0;
}

void pmm_free_page(uint64_t page_physical_address) {
    uint64_t page_index = page_physical_address / PAGE_SIZE;
    uint64_t start_side = hent_kjerne_reserverte_sider();
    if (page_index >= start_side && page_index < totalt_ram_sider) {
        bitmap_clear(page_index);
    }
}

uint64_t memory_manager_get_used_memory(void) {
    uint64_t brukte_sider = 0;
    for (uint64_t i = 0; i < totalt_ram_sider; i++) {
        if (bitmap_test(i)) brukte_sider++;
    }
    return brukte_sider * PAGE_SIZE;
}

uint64_t memory_manager_get_free_memory(void) {
    uint64_t ledige_sider = 0;
    for (uint64_t i = 0; i < totalt_ram_sider; i++) {
        if (!bitmap_test(i)) ledige_sider++;
    }
    return ledige_sider * PAGE_SIZE;
}
