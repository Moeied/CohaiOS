/* =======================================================================
 * COHAI-OS PHYSICAL MEMORY MANAGER (PMM - RUNTIME DYNAMIC BITMAP)
 * Fil: Kernel/Memory/pmm.c
 * DESCRIPTION: Beregner antall 4 KiB fysiske sider og allokerer bitmapen
 *              dynamisk ved runtime basert på BIOS minnestørrelse og
 *              linker-symbolet _kernel_end (uten hardkodede grenser).
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "memory_manager.h"

extern uint64_t bios_total_ram_bytes;
extern uint8_t  _kernel_start[];
extern uint8_t  _kernel_end[];

static uint8_t *pmm_bitmap             = NULL;
static uint64_t bitmap_storrelse_bytes = 0ULL;
static uint64_t totalt_ram_sider       = 0ULL;
static uint64_t antall_brukte_sider    = 0ULL;
static uint64_t forste_frie_sok_side   = 0ULL;
static uint64_t kjerne_reservert_slutt = 0ULL;

void bitmap_set(uint64_t page_index) {
    if (!pmm_bitmap || page_index >= totalt_ram_sider) return;
    uint64_t byte_idx = page_index >> 3;
    uint8_t  bit_mask = (uint8_t)(1U << (page_index & 7ULL));
    if ((*(pmm_bitmap + byte_idx) & bit_mask) == 0U) {
        *(pmm_bitmap + byte_idx) |= bit_mask;
        antall_brukte_sider++;
    }
}

void bitmap_clear(uint64_t page_index) {
    if (!pmm_bitmap || page_index >= totalt_ram_sider) return;
    uint64_t byte_idx = page_index >> 3;
    uint8_t  bit_mask = (uint8_t)(1U << (page_index & 7ULL));
    if ((*(pmm_bitmap + byte_idx) & bit_mask) != 0U) {
        *(pmm_bitmap + byte_idx) &= (uint8_t)(~bit_mask);
        if (antall_brukte_sider > 0ULL) antall_brukte_sider--;
    }
}

int bitmap_test(uint64_t page_index) {
    if (!pmm_bitmap || page_index >= totalt_ram_sider) return 1;
    uint64_t byte_idx = page_index >> 3;
    uint8_t  bit_mask = (uint8_t)(1U << (page_index & 7ULL));
    return ((*(pmm_bitmap + byte_idx) & bit_mask) != 0U) ? 1 : 0;
}

void memory_manager_sett_bios_grense(uint64_t total_bytes) {
    if (total_bytes >= (16ULL * 1024ULL * 1024ULL)) {
        bios_total_ram_bytes = total_bytes;
    }
}

uint64_t hent_kjerne_slutt_adresse(void) {
    return (uint64_t)(uintptr_t)_kernel_end;
}

uint64_t hent_kjerne_reserverte_sider(void) {
    return kjerne_reservert_slutt / PAGE_SIZE;
}

void pmm_init(void) {
    uint64_t total_bytes = bios_total_ram_bytes;
    if (total_bytes < (16ULL * 1024ULL * 1024ULL)) {
        total_bytes = 128ULL * 1024ULL * 1024ULL;
    }

    totalt_ram_sider       = total_bytes / PAGE_SIZE;
    bitmap_storrelse_bytes = (totalt_ram_sider + 7ULL) / 8ULL;

    uint64_t kernel_end_addr = hent_kjerne_slutt_adresse();
    uint64_t bitmap_start    = (kernel_end_addr + PAGE_SIZE - 1ULL) & ~(PAGE_SIZE - 1ULL);
    /* Hopp alltid over det arkitekturelle x86 PC BIOS/VGA/ROM-hullet (0x000A0000 - 0x000FFFFF) */
    if (bitmap_start < 0x00100000ULL) {
        bitmap_start = 0x00100000ULL;
    }
    pmm_bitmap               = (uint8_t *)(uintptr_t)bitmap_start;

    for (uint64_t i = 0ULL; i < bitmap_storrelse_bytes; i++) {
        *(pmm_bitmap + i) = 0U;
    }
    antall_brukte_sider = 0ULL;

    uint64_t total_reservert_bytes = (bitmap_start + bitmap_storrelse_bytes + PAGE_SIZE - 1ULL) & ~(PAGE_SIZE - 1ULL);
    uint64_t reserverte_sider      = total_reservert_bytes / PAGE_SIZE;
    if (reserverte_sider > totalt_ram_sider) {
        reserverte_sider = totalt_ram_sider;
    }

    for (uint64_t side = 0ULL; side < reserverte_sider; side++) {
        bitmap_set(side);
    }

    kjerne_reservert_slutt = total_reservert_bytes;
    forste_frie_sok_side   = reserverte_sider;
}

uint64_t pmm_alloc_page(void) {
    if (!pmm_bitmap || totalt_ram_sider == 0ULL) return 0ULL;

    for (uint64_t side = forste_frie_sok_side; side < totalt_ram_sider; side++) {
        if (bitmap_test(side) == 0) {
            bitmap_set(side);
            forste_frie_sok_side = side + 1ULL;
            return side * PAGE_SIZE;
        }
    }

    uint64_t min_side = kjerne_reservert_slutt / PAGE_SIZE;
    for (uint64_t side = min_side; side < forste_frie_sok_side; side++) {
        if (bitmap_test(side) == 0) {
            bitmap_set(side);
            forste_frie_sok_side = side + 1ULL;
            return side * PAGE_SIZE;
        }
    }

    return 0ULL;
}

void pmm_free_page(uint64_t page_physical_address) {
    if (!pmm_bitmap || page_physical_address < kjerne_reservert_slutt) return;

    uint64_t side = page_physical_address / PAGE_SIZE;
    if (side < totalt_ram_sider) {
        bitmap_clear(side);
        if (side < forste_frie_sok_side) {
            forste_frie_sok_side = side;
        }
    }
}

uint64_t memory_manager_get_used_memory(void) {
    return antall_brukte_sider * PAGE_SIZE;
}

uint64_t memory_manager_get_free_memory(void) {
    if (totalt_ram_sider <= antall_brukte_sider) return 0ULL;
    return (totalt_ram_sider - antall_brukte_sider) * PAGE_SIZE;
}


uint64_t pmm_alloc_contiguous_pages(uint64_t antall_sider) {
    if (!pmm_bitmap || antall_sider == 0ULL || antall_sider > totalt_ram_sider) return 0ULL;

    uint64_t start_sok = kjerne_reservert_slutt / PAGE_SIZE;
    uint64_t run = 0ULL;
    uint64_t run_start = start_sok;

    for (uint64_t side = start_sok; side < totalt_ram_sider; side++) {
        if (bitmap_test(side) == 0) {
            if (run == 0ULL) run_start = side;
            run++;
            if (run == antall_sider) {
                for (uint64_t k = 0ULL; k < antall_sider; k++) {
                    bitmap_set(run_start + k);
                }
                return run_start * PAGE_SIZE;
            }
        } else {
            run = 0ULL;
        }
    }
    return 0ULL;
}

void pmm_free_contiguous_pages(uint64_t start_phys, uint64_t antall_sider) {
    if (!pmm_bitmap || start_phys < kjerne_reservert_slutt || antall_sider == 0ULL) return;
    uint64_t start_side = start_phys / PAGE_SIZE;
    for (uint64_t k = 0ULL; k < antall_sider; k++) {
        if (start_side + k < totalt_ram_sider) {
            bitmap_clear(start_side + k);
        }
    }
}
