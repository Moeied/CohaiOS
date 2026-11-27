/* =======================================================================
 * FILE: Kernel/Memory/vmm.c
 * DESCRIPTION: Agnostisk 64-bit 4-Nivås Fysisk og Virtuell Minne-Infrastruktur.
 *              100% dynamisk RAM-grense fra kernel_entry.asm (BIOS E801).
 * ======================================================================= */

#include "process.h"
#include "memory_manager.h"
#include "shared_api.h"
#include "display_manager.h"
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define PHYS_ADDR_MASK 0x000FFFFFFFFFF000ULL
#define PT_ENTRIES     512ULL
#define PT_SPAN_BYTES  (PT_ENTRIES * PAGE_SIZE) /* 2 MiB per Page Table */

/* Globale master-variabler for hele delsystemet */
extern uint8_t  *pmm_bitmap;
extern uint64_t totalt_ram_sider;
extern uint8_t  *kernel_heap_start;
extern uint8_t  *kernel_heap_ptr;
extern uint8_t  *kernel_heap_end;
extern uint64_t active_kernel_allocations;

extern void bitmap_set(uint64_t page_index);
extern void bitmap_clear(uint64_t page_index);
extern int  bitmap_test(uint64_t page_index);
extern void memory_manager_sett_bios_grense(uint64_t total_bytes);
extern void pmm_free_page(uint64_t page_physical_address);

uint64_t* global_kernel_pml4 = NULL;

void     *global_shared_bridge = 0;
uint64_t global_shared_bridge_phys = 0;

static uint64_t dynamisk_virtuell_markor = 0;
static uint64_t user_space_vaddr_start   = 0;
static uint64_t user_space_vaddr_end     = 0;

/* Globale master-pekere eksporteres til display_manager.c unna hardkoding */
uint64_t backbuffer_fysisk_addr   = 0;
uint64_t backbuffer_virtuell_addr = 0;

extern uint64_t KERNEL_SIZE_SECTORS;
extern uint8_t  _kernel_end[];
extern uint32_t vbe_info_block[];
extern uint32_t bios_total_ram_bytes;

static uint64_t kjerne_reservert_grense = 0;

uint64_t hent_kjerne_reserverte_sider(void) {
    return (kjerne_reservert_grense + (PAGE_SIZE - 1ULL)) / PAGE_SIZE;
}

uint64_t* vmm_create_structure(void) {
    uint64_t physical_frame = pmm_alloc_page();
    if (physical_frame == 0) return NULL;
    uint64_t *structure_base = (uint64_t *)(uintptr_t)physical_frame;
    for (uint64_t i = 0; i < PT_ENTRIES; i++) structure_base[i] = 0;
    return structure_base;
}

/* Intern hjelper: Sikrer at PML4 -> PDPT -> PD -> PT eksisterer for en virtuell adresse */
static bool vmm_sikre_sti_til_pt(uint64_t *pml4, uint64_t vaddr, uint64_t dir_flags) {
    uint64_t pml4_idx = (vaddr >> 39) & 0x1FFULL;
    uint64_t pdpt_idx = (vaddr >> 30) & 0x1FFULL;
    uint64_t pd_idx   = (vaddr >> 21) & 0x1FFULL;

    if ((pml4[pml4_idx] & PAGE_FLAG_PRESENT) == 0) {
        uint64_t *ny_pdpt = vmm_create_structure();
        if (!ny_pdpt) return false;
        pml4[pml4_idx] = ((uint64_t)(uintptr_t)ny_pdpt) | dir_flags;
    } else if (dir_flags & PAGE_FLAG_USER) {
        pml4[pml4_idx] |= PAGE_FLAG_USER;
    }

    uint64_t *pdpt = (uint64_t *)(uintptr_t)(pml4[pml4_idx] & PHYS_ADDR_MASK);
    if ((pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) == 0) {
        uint64_t *ny_pd = vmm_create_structure();
        if (!ny_pd) return false;
        pdpt[pdpt_idx] = ((uint64_t)(uintptr_t)ny_pd) | dir_flags;
    } else if (dir_flags & PAGE_FLAG_USER) {
        pdpt[pdpt_idx] |= PAGE_FLAG_USER;
    }

    uint64_t *pd = (uint64_t *)(uintptr_t)(pdpt[pdpt_idx] & PHYS_ADDR_MASK);
    if ((pd[pd_idx] & PAGE_FLAG_PRESENT) == 0) {
        uint64_t *ny_pt = vmm_create_structure();
        if (!ny_pt) return false;
        pd[pd_idx] = ((uint64_t)(uintptr_t)ny_pt) | dir_flags;
    } else if (dir_flags & PAGE_FLAG_USER) {
        pd[pd_idx] |= PAGE_FLAG_USER;
    }

    return true;
}

bool heap_map_nye_sider(uint64_t start_vaddr, uint64_t antall_sider) {
    if (!global_kernel_pml4 || antall_sider == 0) return false;

    uint64_t active_cr3 = 0;
    asm volatile("mov %%cr3, %0" : "=r" (active_cr3));
    uint64_t *active_pml4 = (uint64_t *)(uintptr_t)(active_cr3 & PHYS_ADDR_MASK);
    uint64_t kernel_cr3   = (uint64_t)(uintptr_t)global_kernel_pml4;

    for (uint64_t i = 0; i < antall_sider; i++) {
        uint64_t virt_adresse = start_vaddr + (i * PAGE_SIZE);
        uint64_t phys_ram = pmm_alloc_page();
        if (phys_ram == 0) return false;

        if (!vmm_sikre_sti_til_pt(global_kernel_pml4, virt_adresse, KERNEL_PAGE_FLAGS)) {
            pmm_free_page(phys_ram);
            return false;
        }

        if (active_pml4 && active_pml4 != global_kernel_pml4) {
            uint64_t pml4_idx = (virt_adresse >> 39) & 0x1FFULL;
            uint64_t pdpt_idx = (virt_adresse >> 30) & 0x1FFULL;
            uint64_t pd_idx   = (virt_adresse >> 21) & 0x1FFULL;
            if ((active_pml4[pml4_idx] & PAGE_FLAG_PRESENT) && (global_kernel_pml4[pml4_idx] & PAGE_FLAG_PRESENT)) {
                uint64_t *act_pdpt = (uint64_t *)(uintptr_t)(active_pml4[pml4_idx] & PHYS_ADDR_MASK);
                uint64_t *krn_pdpt = (uint64_t *)(uintptr_t)(global_kernel_pml4[pml4_idx] & PHYS_ADDR_MASK);
                if ((act_pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) && (krn_pdpt[pdpt_idx] & PAGE_FLAG_PRESENT)) {
                    uint64_t *act_pd = (uint64_t *)(uintptr_t)(act_pdpt[pdpt_idx] & PHYS_ADDR_MASK);
                    uint64_t *krn_pd = (uint64_t *)(uintptr_t)(krn_pdpt[pdpt_idx] & PHYS_ADDR_MASK);
                    act_pd[pd_idx] = krn_pd[pd_idx];
                }
            }
        }

        asm_vmm_map_page_til_kart(virt_adresse, phys_ram | KERNEL_PAGE_FLAGS, kernel_cr3);
        asm volatile("invlpg (%0)" : : "r"(virt_adresse) : "memory");
    }
    return true;
}

int init_memory_manager_dynamic(uint64_t backbuffer_bytes_needed) {
    if (totalt_ram_sider == 0 && bios_total_ram_bytes > 0) {
        memory_manager_sett_bios_grense((uint64_t)bios_total_ram_bytes);
    }

    uint64_t kjerne_slutt = (uint64_t)(uintptr_t)_kernel_end;
    pmm_bitmap = (uint8_t *)(uintptr_t)((kjerne_slutt + (PAGE_SIZE - 1ULL)) & ~(PAGE_SIZE - 1ULL));

    uint64_t bitmap_bytes = (totalt_ram_sider + 7ULL) / 8ULL;
    uint64_t dynamic_allocated_base = ((uint64_t)(uintptr_t)pmm_bitmap + bitmap_bytes + (PAGE_SIZE - 1ULL)) & ~(PAGE_SIZE - 1ULL);

    uint64_t required_pages = (backbuffer_bytes_needed + PAGE_SIZE - 1ULL) / PAGE_SIZE;

    /* 1. Reserver plass til VGA Backbuffer først */
    backbuffer_fysisk_addr   = dynamic_allocated_base;
    backbuffer_virtuell_addr = backbuffer_fysisk_addr + (32ULL * 1024ULL * 1024ULL);

    /* 2. Beregn plassbehov for 4-nivås VMM-tabeller (PML4 + PDPT + PD-er + PT-er + LFB-tabeller) */
    uint64_t vmm_tabell_base     = backbuffer_fysisk_addr + (required_pages * PAGE_SIZE);
    uint64_t total_pt_needed     = (totalt_ram_sider + PT_ENTRIES - 1ULL) / PT_ENTRIES;
    uint64_t total_pd_needed     = (total_pt_needed + PT_ENTRIES - 1ULL) / PT_ENTRIES;
    uint64_t antall_lfb_pt       = 8ULL; /* 8 * 2 MiB = 16 MiB dekket dynamisk for VBE LFB */

    /* 1 PML4 + 1 PDPT + N PD + M PT + 1 LFB_PD + 8 LFB_PT */
    uint64_t vmm_reserverte_sider = 1ULL + 1ULL + total_pd_needed + total_pt_needed + 1ULL + antall_lfb_pt;

    /* 3. Lås alt fysisk minne frem til slutten av VMM-tabellene i PMM */
    kjerne_reservert_grense = vmm_tabell_base + (vmm_reserverte_sider * PAGE_SIZE);
    if (kjerne_reservert_grense < 0x01000000ULL) kjerne_reservert_grense = 0x01000000ULL; /* Laas 0..16 MiB i PMM (beskytter boot-stack 0x7c0000) */

    for (uint64_t i = 0; i < bitmap_bytes; i++) pmm_bitmap[i] = 0xFF;
    uint64_t kjerne_sider = hent_kjerne_reserverte_sider();
    for (uint64_t i = kjerne_sider; i < totalt_ram_sider; i++) bitmap_clear(i);

    /* 4. Bygg 4-nivås PML4-hierarkiet i det dedikerte VMM-området */
    uint64_t neste_vmm_side = vmm_tabell_base;

    uint64_t *pml4 = (uint64_t *)(uintptr_t)neste_vmm_side;
    neste_vmm_side += PAGE_SIZE;
    for (uint64_t i = 0; i < PT_ENTRIES; i++) pml4[i] = 0;
    global_kernel_pml4 = pml4;

    uint64_t *pdpt = (uint64_t *)(uintptr_t)neste_vmm_side;
    neste_vmm_side += PAGE_SIZE;
    for (uint64_t i = 0; i < PT_ENTRIES; i++) pdpt[i] = 0;
    pml4[0] = ((uint64_t)(uintptr_t)pdpt) | USER_PAGE_FLAGS;

    for (uint64_t d = 0; d < total_pd_needed; d++) {
        uint64_t *pd = (uint64_t *)(uintptr_t)neste_vmm_side;
        neste_vmm_side += PAGE_SIZE;
        for (uint64_t i = 0; i < PT_ENTRIES; i++) pd[i] = 0;
        pdpt[d] = ((uint64_t)(uintptr_t)pd) | USER_PAGE_FLAGS;

        for (uint64_t t = 0; t < PT_ENTRIES; t++) {
            uint64_t global_pt_idx = (d * PT_ENTRIES) + t;
            if (global_pt_idx >= total_pt_needed) break;

            uint64_t *pt = (uint64_t *)(uintptr_t)neste_vmm_side;
            neste_vmm_side += PAGE_SIZE;
            for (uint64_t i = 0; i < PT_ENTRIES; i++) pt[i] = 0;

            for (uint64_t entry = 0; entry < PT_ENTRIES; entry++) {
                uint64_t current_page_index = (global_pt_idx * PT_ENTRIES) + entry;
                if (current_page_index < totalt_ram_sider) {
                    uint64_t physical_address = current_page_index * PAGE_SIZE;
                    uint64_t flags = KERNEL_PAGE_FLAGS;
                    if (physical_address < 0x00400000ULL) flags |= PAGE_FLAG_USER;
                    pt[entry] = physical_address | flags;
                }
            }
            pd[t] = ((uint64_t)(uintptr_t)pt) | USER_PAGE_FLAGS;
        }
    }

    /* 5. Map VBE Linear Frame Buffer (LFB) dynamisk fra kernel_entry.asm */
    uint64_t vbe_lfb_phys = (uint64_t)vbe_info_block[1];
    if (vbe_lfb_phys != 0) {
        uint64_t lfb_aligned    = vbe_lfb_phys & ~(PT_SPAN_BYTES - 1ULL);
        uint64_t lfb_pdpt_idx   = (lfb_aligned >> 30) & 0x1FFULL;
        uint64_t lfb_pd_idx     = (lfb_aligned >> 21) & 0x1FFULL;

        uint64_t *lfb_pd = NULL;
        if ((pdpt[lfb_pdpt_idx] & PAGE_FLAG_PRESENT) == 0) {
            lfb_pd = (uint64_t *)(uintptr_t)neste_vmm_side;
            neste_vmm_side += PAGE_SIZE;
            for (uint64_t i = 0; i < PT_ENTRIES; i++) lfb_pd[i] = 0;
            pdpt[lfb_pdpt_idx] = ((uint64_t)(uintptr_t)lfb_pd) | KERNEL_PAGE_FLAGS;
        } else {
            lfb_pd = (uint64_t *)(uintptr_t)(pdpt[lfb_pdpt_idx] & PHYS_ADDR_MASK);
        }

        for (uint64_t t = 0; t < antall_lfb_pt; t++) {
            uint64_t *lfb_pt = (uint64_t *)(uintptr_t)neste_vmm_side;
            neste_vmm_side += PAGE_SIZE;
            for (uint64_t i = 0; i < PT_ENTRIES; i++) {
                uint64_t phys_frame = lfb_aligned + (t * PT_SPAN_BYTES) + (i * PAGE_SIZE);
                lfb_pt[i] = phys_frame | KERNEL_PAGE_FLAGS;
            }
            lfb_pd[lfb_pd_idx + t] = ((uint64_t)(uintptr_t)lfb_pt) | KERNEL_PAGE_FLAGS;
        }
    }

    /* 6. Beregn dynamiske virtuelle grenser ut fra faktisk fysisk RAM-størrelse */
    uint64_t ram_slutt = totalt_ram_sider * PAGE_SIZE;
    dynamisk_virtuell_markor = ((ram_slutt + PT_SPAN_BYTES - 1ULL) / PT_SPAN_BYTES) * PT_SPAN_BYTES;

    /* Kjernens dynamiske VMM-område får de neste 64 MiB (32 PT-er),
     * deretter starter det isolerte brukerland-området (256 MiB) dynamisk. */
    uint64_t kjerne_vmm_slutt = dynamisk_virtuell_markor + (64ULL * 1024ULL * 1024ULL);
    uint64_t max_safe_vaddr   = (vbe_lfb_phys != 0) ? (vbe_lfb_phys & ~(PT_SPAN_BYTES - 1ULL)) : (3ULL * 1024ULL * 1024ULL * 1024ULL);
    if (kjerne_vmm_slutt + (256ULL * 1024ULL * 1024ULL) > max_safe_vaddr) {
        kjerne_vmm_slutt = (max_safe_vaddr > (256ULL * 1024ULL * 1024ULL))
        ? (max_safe_vaddr - (256ULL * 1024ULL * 1024ULL))
        : (1024ULL * 1024ULL * 1024ULL);
    }
    user_space_vaddr_start = kjerne_vmm_slutt;
    user_space_vaddr_end   = kjerne_vmm_slutt + (256ULL * 1024ULL * 1024ULL);
    /* Aktiver det nye 64-bits 4-nivås sidehierarkiet i CR3 */
    init_paging_hardware((uint64_t)(uintptr_t)pml4);
    /* 7. Plasser kjerneheapen i sitt eget virtuelle VMM-område over fysisk RAM */
    uint64_t heap_virt_base = dynamisk_virtuell_markor;
    dynamisk_virtuell_markor += (4ULL * 1024ULL * 1024ULL);
    kernel_heap_start = (uint8_t *)(uintptr_t)heap_virt_base;
    kernel_heap_ptr   = kernel_heap_start;
    kernel_heap_end   = kernel_heap_start;
    if (!heap_map_nye_sider(heap_virt_base, 4ULL)) {
        return 0;
    }
    kernel_heap_end = kernel_heap_start + (4ULL * PAGE_SIZE);
    return 1;
}
uint64_t vmm_alloker_bruker_side(uint64_t adresserom_cr3) {
    uint64_t phys_ram = pmm_alloc_page();
    if (phys_ram == 0) return 0;
    uint64_t kjerne_cr3;
    asm volatile("mov %%cr3, %0" : "=r" (kjerne_cr3));
    if (adresserom_cr3 == 0 || adresserom_cr3 == kjerne_cr3) {
        asm_vmm_map_page_til_kart(phys_ram, phys_ram | KERNEL_PAGE_FLAGS, kjerne_cr3);
        uint8_t *rens = (uint8_t *)(uintptr_t)phys_ram;
        for (uint64_t i = 0; i < PAGE_SIZE; i++) rens[i] = 0;
        return phys_ram;
    }
    return 0;
}
uint64_t vmm_alloker_sammenhengende_sider(uint64_t antall_sider) {
    if (antall_sider == 0) return 0;
    uint64_t start_side = hent_kjerne_reserverte_sider();
    if (start_side < 4096ULL) start_side = 4096ULL; /* Hold sammenhengende VMM-buffere over 16 MiB (unna boot/kjerne-stacker) */
    uint64_t funnet_start = 0;
    uint64_t sammenhengende_teller = 0;
    for (uint64_t i = start_side; i < totalt_ram_sider; i++) {
        if (!bitmap_test(i)) {
            if (sammenhengende_teller == 0) funnet_start = i;
            sammenhengende_teller++;
            if (sammenhengende_teller == antall_sider) {
                for (uint64_t j = 0; j < antall_sider; j++) {
                    bitmap_set(funnet_start + j);
                }
                uint64_t fysisk_start = funnet_start * PAGE_SIZE;
                uint8_t *rens = (uint8_t *)(uintptr_t)fysisk_start;
                for (uint64_t b = 0; b < antall_sider * PAGE_SIZE; b++) rens[b] = 0;
                return fysisk_start;
            }
        } else {
            sammenhengende_teller = 0;
            funnet_start = 0;
        }
    }
    return 0;
}
void vmm_frigjor_sammenhengende_sider(uint64_t start_addr, uint64_t antall_sider) {
    if (start_addr == 0 || antall_sider == 0) return;
    for (uint64_t i = 0; i < antall_sider; i++) {
        pmm_free_page(start_addr + (i * PAGE_SIZE));
    }
}
void* vmm_alloker_virtuelle_sider(uint64_t antall_sider) {
    if (antall_sider == 0 || dynamisk_virtuell_markor == 0 || !global_kernel_pml4) {
        return NULL;
    }
    uint64_t active_cr3 = 0;
    asm volatile("mov %%cr3, %0" : "=r" (active_cr3));
    uint64_t *active_pml4 = (uint64_t *)(uintptr_t)(active_cr3 & PHYS_ADDR_MASK);
    uint64_t kernel_cr3   = (uint64_t)(uintptr_t)global_kernel_pml4;
    uint64_t start_vaddr = dynamisk_virtuell_markor;
    for (uint64_t i = 0; i < antall_sider; i++) {
        uint64_t virt_adresse = start_vaddr + (i * PAGE_SIZE);
        uint64_t phys_ram = pmm_alloc_page();
        if (phys_ram == 0 || !vmm_sikre_sti_til_pt(global_kernel_pml4, virt_adresse, KERNEL_PAGE_FLAGS)) {
            if (phys_ram) pmm_free_page(phys_ram);
            vmm_frigjor_virtuelle_sider((void *)(uintptr_t)start_vaddr, i);
            return NULL;
        }
        if (active_pml4 && active_pml4 != global_kernel_pml4) {
            uint64_t pml4_idx = (virt_adresse >> 39) & 0x1FFULL;
            uint64_t pdpt_idx = (virt_adresse >> 30) & 0x1FFULL;
            uint64_t pd_idx   = (virt_adresse >> 21) & 0x1FFULL;
            if ((active_pml4[pml4_idx] & PAGE_FLAG_PRESENT) && (global_kernel_pml4[pml4_idx] & PAGE_FLAG_PRESENT)) {
                uint64_t *act_pdpt = (uint64_t *)(uintptr_t)(active_pml4[pml4_idx] & PHYS_ADDR_MASK);
                uint64_t *krn_pdpt = (uint64_t *)(uintptr_t)(global_kernel_pml4[pml4_idx] & PHYS_ADDR_MASK);
                if ((act_pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) && (krn_pdpt[pdpt_idx] & PAGE_FLAG_PRESENT)) {
                    uint64_t *act_pd = (uint64_t *)(uintptr_t)(act_pdpt[pdpt_idx] & PHYS_ADDR_MASK);
                    uint64_t *krn_pd = (uint64_t *)(uintptr_t)(krn_pdpt[pdpt_idx] & PHYS_ADDR_MASK);
                    act_pd[pd_idx] = krn_pd[pd_idx];
                }
            }
        }
        asm_vmm_map_page_til_kart(virt_adresse, phys_ram | KERNEL_PAGE_FLAGS, kernel_cr3);
    }
    dynamisk_virtuell_markor += (antall_sider * PAGE_SIZE);
    uint8_t *rens = (uint8_t *)(uintptr_t)start_vaddr;
    for (uint64_t b = 0; b < antall_sider * PAGE_SIZE; b++) rens[b] = 0;
    return (void *)(uintptr_t)start_vaddr;
}
void vmm_frigjor_virtuelle_sider(void* start_vaddr, uint64_t antall_sider) {
    if (!start_vaddr || antall_sider == 0 || !global_kernel_pml4) return;
    uint64_t base = (uint64_t)(uintptr_t)start_vaddr;
    for (uint64_t i = 0; i < antall_sider; i++) {
        uint64_t virt_adresse = base + (i * PAGE_SIZE);
        uint64_t pml4_idx = (virt_adresse >> 39) & 0x1FFULL;
        uint64_t pdpt_idx = (virt_adresse >> 30) & 0x1FFULL;
        uint64_t pd_idx   = (virt_adresse >> 21) & 0x1FFULL;
        uint64_t pt_idx   = (virt_adresse >> 12) & 0x1FFULL;
        if ((global_kernel_pml4[pml4_idx] & PAGE_FLAG_PRESENT) == 0) continue;
        uint64_t *pdpt = (uint64_t *)(uintptr_t)(global_kernel_pml4[pml4_idx] & PHYS_ADDR_MASK);
        if ((pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) == 0) continue;
        uint64_t *pd = (uint64_t *)(uintptr_t)(pdpt[pdpt_idx] & PHYS_ADDR_MASK);
        if ((pd[pd_idx] & PAGE_FLAG_PRESENT) == 0) continue;
        uint64_t *pt = (uint64_t *)(uintptr_t)(pd[pd_idx] & PHYS_ADDR_MASK);
        if (pt[pt_idx] & PAGE_FLAG_PRESENT) {
            pmm_free_page(pt[pt_idx] & PHYS_ADDR_MASK);
            pt[pt_idx] = 0;
            asm volatile("invlpg (%0)" :: "r" (virt_adresse) : "memory");
        }
    }
}
uint64_t vmm_virtuell_til_fysisk(uint64_t adresserom_cr3, uint64_t vaddr) {
    uint64_t cr3 = adresserom_cr3;
    if (cr3 == 0) asm volatile("mov %%cr3, %0" : "=r"(cr3));
    if (cr3 == 0) return 0;
    uint64_t *pml4 = (uint64_t *)(uintptr_t)(cr3 & PHYS_ADDR_MASK);
    uint64_t pml4_idx = (vaddr >> 39) & 0x1FFULL;
    uint64_t pdpt_idx = (vaddr >> 30) & 0x1FFULL;
    uint64_t pd_idx   = (vaddr >> 21) & 0x1FFULL;
    uint64_t pt_idx   = (vaddr >> 12) & 0x1FFULL;
    if ((pml4[pml4_idx] & PAGE_FLAG_PRESENT) == 0) return 0;
    uint64_t *pdpt = (uint64_t *)(uintptr_t)(pml4[pml4_idx] & PHYS_ADDR_MASK);
    if ((pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) == 0) return 0;
    uint64_t *pd = (uint64_t *)(uintptr_t)(pdpt[pdpt_idx] & PHYS_ADDR_MASK);
    if ((pd[pd_idx] & PAGE_FLAG_PRESENT) == 0) return 0;
    uint64_t *pt = (uint64_t *)(uintptr_t)(pd[pd_idx] & PHYS_ADDR_MASK);
    if ((pt[pt_idx] & PAGE_FLAG_PRESENT) == 0) return 0;
    return (pt[pt_idx] & PHYS_ADDR_MASK) | (vaddr & 0xFFFULL);
}
void* vmm_oversett_bruker_peker(uint64_t bruker_vaddr) {
    if (bruker_vaddr == 0) return NULL;
    uint64_t cr3 = 0;
    asm volatile("mov %%cr3, %0" : "=r"(cr3));
    if (cr3 != 0 && vmm_virtuell_til_fysisk(cr3, bruker_vaddr) == 0) {
        return NULL;
    }
    return (void *)(uintptr_t)bruker_vaddr;
}
uint64_t vmm_hent_user_base_vaddr(void) {
    return user_space_vaddr_start;
}
uint64_t vmm_hent_user_stack_base_vaddr(void) {
    return user_space_vaddr_start + (128ULL * 1024ULL * 1024ULL);
}
uint64_t vmm_opprett_adresserom(void) {
    if (!global_kernel_pml4) return 0;
    uint64_t *ny_pml4 = vmm_create_structure();
    if (!ny_pml4) return 0;
    /* Speil kjernens PML4-oppføringer, men klon PML4[0] sitt PDPT/PD-tre
     * slik at brukerland-sonen (user_space_vaddr_start .. user_space_vaddr_end) holdes isolert */
    for (uint64_t i = 0; i < PT_ENTRIES; i++) {
        ny_pml4[i] = global_kernel_pml4[i];
    }
    if (global_kernel_pml4[0] & PAGE_FLAG_PRESENT) {
        uint64_t *kjerne_pdpt = (uint64_t *)(uintptr_t)(global_kernel_pml4[0] & PHYS_ADDR_MASK);
        uint64_t *ny_pdpt = vmm_create_structure();
        if (!ny_pdpt) {
            pmm_free_page((uint64_t)(uintptr_t)ny_pml4);
            return 0;
        }
        for (uint64_t d = 0; d < PT_ENTRIES; d++) {
            ny_pdpt[d] = kjerne_pdpt[d];
        }
        ny_pml4[0] = ((uint64_t)(uintptr_t)ny_pdpt) | USER_PAGE_FLAGS;
        /* Isoler brukerland-PD-oppføringene i dette prosesskartet */
        for (uint64_t v = user_space_vaddr_start; v < user_space_vaddr_end; v += PT_SPAN_BYTES) {
            uint64_t pdpt_idx = (v >> 30) & 0x1FFULL;
            uint64_t pd_idx   = (v >> 21) & 0x1FFULL;
            if (ny_pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) {
                uint64_t *orig_pd = (uint64_t *)(uintptr_t)(kjerne_pdpt[pdpt_idx] & PHYS_ADDR_MASK);
                if (ny_pdpt[pdpt_idx] == kjerne_pdpt[pdpt_idx]) {
                    uint64_t *klonet_pd = vmm_create_structure();
                    if (!klonet_pd) return 0;
                    for (uint64_t e = 0; e < PT_ENTRIES; e++) klonet_pd[e] = orig_pd[e];
                    ny_pdpt[pdpt_idx] = ((uint64_t)(uintptr_t)klonet_pd) | USER_PAGE_FLAGS;
                }
                uint64_t *prosess_pd = (uint64_t *)(uintptr_t)(ny_pdpt[pdpt_idx] & PHYS_ADDR_MASK);
                prosess_pd[pd_idx] = 0;
            }
        }
    }
    return (uint64_t)(uintptr_t)ny_pml4;
}
bool vmm_alloker_sider_i_adresserom(uint64_t adresserom_cr3,
                                    uint64_t start_vaddr,
                                    uint64_t antall_sider,
                                    uint64_t flags) {
    if (adresserom_cr3 == 0 || antall_sider == 0) return false;
    uint64_t *pml4 = (uint64_t *)(uintptr_t)(adresserom_cr3 & PHYS_ADDR_MASK);
    for (uint64_t i = 0; i < antall_sider; i++) {
        uint64_t virt_adresse = start_vaddr + (i * PAGE_SIZE);
        uint64_t phys_ram = pmm_alloc_page();
        if (phys_ram == 0) return false;
        uint8_t *rens = (uint8_t *)(uintptr_t)phys_ram;
        for (uint64_t b = 0; b < PAGE_SIZE; b++) rens[b] = 0;
        if (!vmm_sikre_sti_til_pt(pml4, virt_adresse, flags)) {
            pmm_free_page(phys_ram);
            return false;
        }
        asm_vmm_map_page_til_kart(virt_adresse, phys_ram | flags, adresserom_cr3);
    }
    return true;
                                    }
                                    void vmm_frigjor_adresserom(uint64_t adresserom_cr3) {
                                        if (adresserom_cr3 == 0 || adresserom_cr3 == (uint64_t)(uintptr_t)global_kernel_pml4) {
                                            return;
                                        }
                                        uint64_t *pml4 = (uint64_t *)(uintptr_t)(adresserom_cr3 & PHYS_ADDR_MASK);
                                        for (uint64_t v = user_space_vaddr_start; v < user_space_vaddr_end; v += PT_SPAN_BYTES) {
                                            uint64_t pml4_idx = (v >> 39) & 0x1FFULL;
                                            uint64_t pdpt_idx = (v >> 30) & 0x1FFULL;
                                            uint64_t pd_idx   = (v >> 21) & 0x1FFULL;
                                            if ((pml4[pml4_idx] & PAGE_FLAG_PRESENT) == 0) continue;
                                            uint64_t *pdpt = (uint64_t *)(uintptr_t)(pml4[pml4_idx] & PHYS_ADDR_MASK);
                                            if ((pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) == 0) continue;
                                            uint64_t *pd = (uint64_t *)(uintptr_t)(pdpt[pdpt_idx] & PHYS_ADDR_MASK);
                                            if (pd[pd_idx] & PAGE_FLAG_PRESENT) {
                                                uint64_t *pt = (uint64_t *)(uintptr_t)(pd[pd_idx] & PHYS_ADDR_MASK);
                                                for (uint64_t pte_idx = 0; pte_idx < PT_ENTRIES; pte_idx++) {
                                                    if (pt[pte_idx] & PAGE_FLAG_PRESENT) {
                                                        pmm_free_page(pt[pte_idx] & PHYS_ADDR_MASK);
                                                    }
                                                }
                                                pmm_free_page((uint64_t)(uintptr_t)pt);
                                                pd[pd_idx] = 0;
                                            }
                                        }
                                        if (pml4[0] & PAGE_FLAG_PRESENT) {
                                            pmm_free_page(pml4[0] & PHYS_ADDR_MASK);
                                        }
                                        pmm_free_page((uint64_t)(uintptr_t)pml4);
                                    }
                                    bool vmm_map_bruker_side(uint64_t adresserom_cr3, uint64_t vaddr) {
                                        return vmm_alloker_sider_i_adresserom(adresserom_cr3, vaddr & ~(PAGE_SIZE - 1ULL), 1ULL, USER_PAGE_FLAGS);
                                    }
                                    bool vmm_opprett_dynamisk_ipc_bro(app_launch_context_t* ctx) {
                                        (void)ctx;
                                        return false;
                                    }
                                    uint64_t vmm_alloker_bruker_heap_blokk(uint64_t adresserom_cr3, uint64_t b) {
                                        (void)adresserom_cr3;
                                        (void)b;
                                        return 0;
                                    }
                                    void vmm_frigjor_bruker_heap_blokk(uint64_t adresserom_cr3, uint64_t v) {
                                        (void)adresserom_cr3;
                                        (void)v;
                                    }
