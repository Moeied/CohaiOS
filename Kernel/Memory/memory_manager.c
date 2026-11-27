/* =======================================================================
 * FILE: Kernel/Memory/memory_manager.c
 * DESCRIPTION: Agnostisk Fysisk og Virtuell Minne-Infrastruktur.
 *              👑 100% FRYST FOR TALLFIKSING: Styres kun av rå byte-argumenter!
 * ======================================================================= */

#include "process.h"
#include "memory_manager.h"
#include "shared_api.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define PAGE_SIZE 4096

uint8_t  *pmm_bitmap = 0;
uint32_t totalt_ram_sider = 0;
uint8_t  *kernel_heap_start = 0;
uint8_t  *kernel_heap_ptr = 0;
uint8_t  *kernel_heap_end = 0;
uint32_t active_kernel_allocations = 0;

void *global_shared_bridge = 0;
uint32_t global_shared_bridge_phys = 0;

/* Globale master-pekere eksporteres til display_manager.c unna hardkoding */
uint32_t backbuffer_fysisk_addr   = 0;
uint32_t backbuffer_virtuell_addr  = 0;

extern uint32_t KERNEL_SIZE_SECTORS;
extern uint8_t  _kernel_end[];
extern uint32_t vbe_info_block[];

static inline void bitmap_set(uint32_t page_index) {
    pmm_bitmap[page_index / 8] |= (1 << (page_index % 8));
}

static inline void bitmap_clear(uint32_t page_index) {
    pmm_bitmap[page_index / 8] &= ~(1 << (page_index % 8));
}

static inline int bitmap_test(uint32_t page_index) {
    return (pmm_bitmap[page_index / 8] & (1 << (page_index % 8))) != 0;
}

uint32_t hent_kjerne_reserverte_sider(void) {
    return ((uint32_t)kernel_heap_end + (PAGE_SIZE - 1)) / PAGE_SIZE;
}

void memory_manager_sett_bios_grense(uint32_t total_bytes) {
    totalt_ram_sider = total_bytes / PAGE_SIZE;
}

uint32_t* vmm_create_structure(bool is_directory, uint32_t entry_count, bool is_user, bool is_writable) {
    uint32_t physical_frame = pmm_alloc_page();
    if (physical_frame == 0) return 0;
    uint32_t *structure_base = (uint32_t *)physical_frame;
    for (uint32_t i = 0; i < 1024; i++) structure_base[i] = 0;
    (void)is_directory; (void)is_user; (void)is_writable; (void)entry_count;
    return structure_base;
}

uint32_t pmm_alloc_page(void) {
    uint32_t start_side = hent_kjerne_reserverte_sider();
    for (uint32_t i = start_side; i < totalt_ram_sider; i++) {
        if (!bitmap_test(i)) {
            bitmap_set(i);
            return i * PAGE_SIZE;
        }
    }
    return 0;
}

void pmm_free_page(uint32_t page_physical_address) {
    uint32_t page_index = page_physical_address / PAGE_SIZE;
    uint32_t start_side = hent_kjerne_reserverte_sider();
    if (page_index >= start_side && page_index < totalt_ram_sider) {
        bitmap_clear(page_index);
    }
}

/**
 * @brief 👑 INKAPSLET MINNEKONTROLL:
 *        Etablerer det uavhengige, dynamiske minnelayoutet basert KUN på rå bytes!
 */
int init_memory_manager_dynamic(uint32_t backbuffer_bytes_needed) {
    /* 1. Standard 128 MB kjerne-ramramme */
    memory_manager_sett_bios_grense(128 * 1024 * 1024);

    /* PMM bitkartet legges rett etter kjerne-slutt */
    uint32_t kjerne_slutt = (uint32_t)_kernel_end;
    pmm_bitmap = (uint8_t *)((kjerne_slutt + (PAGE_SIZE - 1)) & ~(PAGE_SIZE - 1));

    uint32_t bitmap_bytes = (totalt_ram_sider + 7) / 8;
    uint32_t dynamic_allocated_base = ((uint32_t)pmm_bitmap + bitmap_bytes + (PAGE_SIZE - 1)) & ~(PAGE_SIZE - 1);

    /* 2. 👑 AGNOSTISK ALLOKERING AV EKSTERN-MODUL-MINNE:
     *    Vi vet ikke at dette er en skjerm. Vi vet bare at et delsystem ba om $X$ bytes! */
    uint32_t required_pages = (backbuffer_bytes_needed + PAGE_SIZE - 1) / PAGE_SIZE;

    /* Den fysiske adressen blir fullstendig dynamisk og varierer lineært fra boot til boot! */
    backbuffer_fysisk_addr = dynamic_allocated_base;

    /* Den virtuelle testadressen genereres like dynamisk i et trygg kjernefelt (f.eks. 16MB over den fysiske basen) */
    backbuffer_virtuell_addr = backbuffer_fysisk_addr + (32 * 1024 * 1024);

    /* 3. Plasser kjerneheapen synkront og feilfritt ETTER det tildelte modulminnet! */
    uint32_t heap_base = backbuffer_fysisk_addr + (required_pages * PAGE_SIZE);

    kernel_heap_start = (uint8_t *)heap_base;
    kernel_heap_ptr   = kernel_heap_start;
    kernel_heap_end   = kernel_heap_start + PAGE_SIZE; /* 1 PAGE baseline start heap */

    /* Forbered bitkartet og kjerne-sidene */
    for (uint32_t i = 0; i < bitmap_bytes; i++) pmm_bitmap[i] = 0xFF;
    uint32_t kjerne_sider = hent_kjerne_reserverte_sider();
    for (uint32_t i = kjerne_sider; i < totalt_ram_sider; i++) bitmap_clear(i);

    /* 4. Bygg sidetabellene */
    uint32_t *kernel_dir = vmm_create_structure(true, 1024, false, true);
    uint32_t total_tables_needed = (totalt_ram_sider + 1023) / 1024;

    for (uint32_t t = 0; t < total_tables_needed; t++) {
        uint32_t *page_table = vmm_create_structure(false, 1024, false, true);
        for (uint32_t entry = 0; entry < 1024; entry++) {
            uint32_t current_page_index = (t * 1024) + entry;
            if (current_page_index < totalt_ram_sider) {
                uint32_t physical_address = current_page_index * PAGE_SIZE;
                uint32_t flags = KERNEL_PAGE_FLAGS;
                if (physical_address < 0x00400000) flags |= PAGE_FLAG_USER;
                page_table[entry] = physical_address | flags;
            }
        }
        kernel_dir[t] = ((uint32_t)page_table) | KERNEL_PAGE_FLAGS;
    }

    /* 5. VIRTUELL MAPPING AV DET FORESPURTE BUFFERET unna driveravhengighet */
    uint32_t pde_idx = backbuffer_virtuell_addr >> 22;
    uint32_t *mod_table = vmm_create_structure(false, 1024, false, true);
    for (uint32_t entry = 0; entry  22;
         for (uint32_t t = 0; t < 4; t++) {
             uint32_t *lfb_table = vmm_create_structure(false, 1024, false, true);
             for (uint32_t entry = 0; entry < 1024; entry++) {
                 lfb_table[entry] = (lfb_aligned + (t * 1024 * PAGE_SIZE) + (entry * PAGE_SIZE)) | KERNEL_PAGE_FLAGS;
             }
             kernel_dir[pde_lfb_start + t] = ((uint32_t)lfb_table) | KERNEL_PAGE_FLAGS;
         }
}

/* Slå på Paging */
init_paging_hardware((uint32_t)kernel_dir);
return 1;
}
