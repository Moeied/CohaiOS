/* =======================================================================
 * COHAI-OS VIRTUAL MEMORY MANAGER (VMM - LINKED-LIST VMA & ON-DEMAND PT)
 * Fil: Kernel/Memory/vmm.c
 * DESCRIPTION: Dynamisk 64-bits virtuell minneforvalter uten faste soner.
 *              - Sidetabeller (PML4/PDPT/PD/PT) allokeres on-demand fra PMM.
 *              - Virtuelle minneområder spores ved runtime via en lenket
 *                liste (vm_area_t) som vokser og krymper etter behov.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "memory_manager.h"

#define PT_ENTRIES         512ULL
#define PHYS_ADDR_MASK     0x000FFFFFFFFFF000ULL
#define PT_SPAN_BYTES      (PT_ENTRIES * PAGE_SIZE)

extern void pmm_init(void);
extern void init_kernel_heap(uint64_t start_vaddr, uint64_t initial_size_bytes);

typedef struct __attribute__((packed)) {
    uint16_t width;
    uint16_t height;
    uint32_t addr;
    uint16_t mode;
} vbe_boot_info_t;

extern vbe_boot_info_t vbe_info_block;

typedef struct vm_area {
    uint64_t start;
    uint64_t size;
    uint64_t flags;
    struct vm_area *next;
} vm_area_t;

uint64_t  *global_kernel_pml4     = NULL;
void      *global_shared_bridge   = NULL;
static vm_area_t *kernel_vma_head       = NULL;
static uint64_t   vma_search_floor      = 0ULL;
static uint64_t   user_space_vaddr_base = 0ULL;
static uint64_t   user_space_vaddr_top  = 0ULL;

uint64_t backbuffer_fysisk_addr   = 0ULL;
uint64_t backbuffer_virtuell_addr = 0ULL;
uint64_t backbuffer_storrelse     = 0ULL;

static vm_area_t *vma_free_nodes = NULL;

static vm_area_t* vma_alloc_node(void) {
    if (vma_free_nodes == NULL) {
        uint64_t page = pmm_alloc_page();
        if (page == 0ULL) return NULL;
        vm_area_t *arr = (vm_area_t *)(uintptr_t)page;
        uint64_t count = PAGE_SIZE / sizeof(vm_area_t);
        for (uint64_t i = 0ULL; i < count; i++) {
            arr[i].next = vma_free_nodes;
            vma_free_nodes = &arr[i];
        }
    }
    vm_area_t *node = vma_free_nodes;
    vma_free_nodes = node->next;
    node->start = 0ULL;
    node->size  = 0ULL;
    node->flags = 0ULL;
    node->next  = NULL;
    return node;
}

static void vma_free_node(vm_area_t *node) {
    if (!node) return;
    node->next = vma_free_nodes;
    vma_free_nodes = node;
}

uint64_t* vmm_create_structure(void) {
    uint64_t phys = pmm_alloc_page();
    if (phys == 0ULL) return NULL;
    uint64_t *tbl = (uint64_t *)(uintptr_t)phys;
    for (uint64_t i = 0ULL; i < PT_ENTRIES; i++) {
        tbl[i] = 0ULL;
    }
    return tbl;
}

static bool vmm_sikre_sti_til_pt(uint64_t *pml4, uint64_t virt_addr, uint64_t flags) {
    uint64_t pml4_idx = (virt_addr >> 39) & 0x1FFULL;
    uint64_t pdpt_idx = (virt_addr >> 30) & 0x1FFULL;
    uint64_t pd_idx   = (virt_addr >> 21) & 0x1FFULL;

    uint64_t dir_flags = (flags & PAGE_FLAG_USER) ? USER_PAGE_FLAGS : KERNEL_PAGE_FLAGS;

    if ((pml4[pml4_idx] & PAGE_FLAG_PRESENT) == 0ULL) {
        uint64_t *ny_pdpt = vmm_create_structure();
        if (!ny_pdpt) return false;
        pml4[pml4_idx] = ((uint64_t)(uintptr_t)ny_pdpt) | dir_flags;
    } else if (flags & PAGE_FLAG_USER) {
        pml4[pml4_idx] |= PAGE_FLAG_USER;
    }

    uint64_t *pdpt = (uint64_t *)(uintptr_t)(pml4[pml4_idx] & PHYS_ADDR_MASK);
    if ((pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) == 0ULL) {
        uint64_t *ny_pd = vmm_create_structure();
        if (!ny_pd) return false;
        pdpt[pdpt_idx] = ((uint64_t)(uintptr_t)ny_pd) | dir_flags;
    } else if (flags & PAGE_FLAG_USER) {
        pdpt[pdpt_idx] |= PAGE_FLAG_USER;
    }

    uint64_t *pd = (uint64_t *)(uintptr_t)(pdpt[pdpt_idx] & PHYS_ADDR_MASK);
    if ((pd[pd_idx] & PAGE_FLAG_PRESENT) == 0ULL) {
        uint64_t *ny_pt = vmm_create_structure();
        if (!ny_pt) return false;
        pd[pd_idx] = ((uint64_t)(uintptr_t)ny_pt) | dir_flags;
    } else if (flags & PAGE_FLAG_USER) {
        pd[pd_idx] |= PAGE_FLAG_USER;
    }

    return true;
}


void vmm_sikre_sti_for_asm(uint64_t virt_addr, uint64_t pml4_phys) {
    if (pml4_phys == 0ULL) return;
    uint64_t *pml4 = (uint64_t *)(uintptr_t)(pml4_phys & PHYS_ADDR_MASK);
    vmm_sikre_sti_til_pt(pml4, virt_addr, KERNEL_PAGE_FLAGS);
}

static bool vmm_map_single_page(uint64_t *pml4, uint64_t virt_addr, uint64_t phys_addr, uint64_t flags) {
    if (!vmm_sikre_sti_til_pt(pml4, virt_addr, flags)) return false;

    uint64_t pml4_idx = (virt_addr >> 39) & 0x1FFULL;
    uint64_t pdpt_idx = (virt_addr >> 30) & 0x1FFULL;
    uint64_t pd_idx   = (virt_addr >> 21) & 0x1FFULL;
    uint64_t pt_idx   = (virt_addr >> 12) & 0x1FFULL;

    uint64_t *pdpt = (uint64_t *)(uintptr_t)(pml4[pml4_idx] & PHYS_ADDR_MASK);
    uint64_t *pd   = (uint64_t *)(uintptr_t)(pdpt[pdpt_idx] & PHYS_ADDR_MASK);
    uint64_t *pt   = (uint64_t *)(uintptr_t)(pd[pd_idx] & PHYS_ADDR_MASK);

    pt[pt_idx] = (phys_addr & PHYS_ADDR_MASK) | flags;
    asm volatile("invlpg (%0)" :: "r"(virt_addr) : "memory");
    return true;
}

static void vmm_unmap_single_page(uint64_t *pml4, uint64_t virt_addr, bool free_phys) {
uint64_t pml4_idx = (virt_addr >> 39) & 0x1FFULL;
uint64_t pdpt_idx = (virt_addr >> 30) & 0x1FFULL;
uint64_t pd_idx   = (virt_addr >> 21) & 0x1FFULL;
uint64_t pt_idx   = (virt_addr >> 12) & 0x1FFULL;
if ((pml4[pml4_idx] & PAGE_FLAG_PRESENT) == 0ULL) return;
uint64_t *pdpt = (uint64_t *)(uintptr_t)(pml4[pml4_idx] & PHYS_ADDR_MASK);
if ((pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) == 0ULL) return;
uint64_t *pd = (uint64_t *)(uintptr_t)(pdpt[pdpt_idx] & PHYS_ADDR_MASK);
if ((pd[pd_idx] & PAGE_FLAG_PRESENT) == 0ULL) return;
uint64_t *pt = (uint64_t *)(uintptr_t)(pd[pd_idx] & PHYS_ADDR_MASK);
if (pt[pt_idx] & PAGE_FLAG_PRESENT) {
if (free_phys) {
pmm_free_page(pt[pt_idx] & PHYS_ADDR_MASK);
}
pt[pt_idx] = 0ULL;
asm volatile("invlpg (%0)" :: "r"(virt_addr) : "memory");
}
}
static uint64_t vma_insert_region(uint64_t size_bytes, uint64_t flags) {
uint64_t aligned_size = (size_bytes + PAGE_SIZE - 1ULL) & ~(PAGE_SIZE - 1ULL);
if (aligned_size == 0ULL) return 0ULL;
uint64_t candidate = vma_search_floor;
vm_area_t *prev = NULL;
vm_area_t *cur  = kernel_vma_head;
while (cur != NULL) {
if (candidate + aligned_size <= cur->start) {
break;
}
uint64_t cur_end = (cur->start + cur->size + PAGE_SIZE - 1ULL) & ~(PAGE_SIZE - 1ULL);
if (cur_end > candidate) {
candidate = cur_end;
}
prev = cur;
cur  = cur->next;
}
uint64_t lfb_s = ((uint64_t)vbe_info_block.addr) & ~(PAGE_SIZE - 1ULL);
    uint64_t lfb_e = (lfb_s > 0ULL) ? ((lfb_s + ((uint64_t)vbe_info_block.width * (uint64_t)vbe_info_block.height * 4ULL) + PAGE_SIZE - 1ULL) & ~(PAGE_SIZE - 1ULL)) : 0ULL;
    if (lfb_s > 0ULL && candidate < lfb_e && (candidate + aligned_size) > lfb_s) {
        candidate = (lfb_e + PT_SPAN_BYTES - 1ULL) & ~(PT_SPAN_BYTES - 1ULL);
    }
    if (user_space_vaddr_base > 0ULL && candidate < user_space_vaddr_top && (candidate + aligned_size) > user_space_vaddr_base) {
candidate = user_space_vaddr_top;
while (cur != NULL) {
if (candidate + aligned_size <= cur->start) break;
uint64_t cur_end = (cur->start + cur->size + PAGE_SIZE - 1ULL) & ~(PAGE_SIZE - 1ULL);
if (cur_end > candidate) candidate = cur_end;
prev = cur;
cur  = cur->next;
}
}
vm_area_t *node = vma_alloc_node();
if (!node) return 0ULL;
node->start = candidate;
node->size  = aligned_size;
node->flags = flags;
node->next  = cur;
if (prev == NULL) {
kernel_vma_head = node;
} else {
prev->next = node;
}
return candidate;
}
void* vmm_alloker_virtuelle_sider(uint64_t antall_sider) {
if (!global_kernel_pml4 || antall_sider == 0ULL) return NULL;
uint64_t bytes = antall_sider * PAGE_SIZE;
uint64_t vbase = vma_insert_region(bytes, KERNEL_PAGE_FLAGS);
if (vbase == 0ULL) return NULL;
for (uint64_t i = 0ULL; i < antall_sider; i++) {
uint64_t phys = pmm_alloc_page();
if (phys == 0ULL || !vmm_map_single_page(global_kernel_pml4, vbase + (i * PAGE_SIZE), phys, KERNEL_PAGE_FLAGS)) {
if (phys != 0ULL) pmm_free_page(phys);
vmm_frigjor_virtuelle_sider((void *)(uintptr_t)vbase, i);
return NULL;
}
}
return (void *)(uintptr_t)vbase;
}
void vmm_frigjor_virtuelle_sider(void* start_vaddr, uint64_t antall_sider) {
    uint64_t virt_start = (uint64_t)(uintptr_t)start_vaddr;
    if (!global_kernel_pml4 || virt_start == 0ULL) return;

    vm_area_t *prev = NULL;
    vm_area_t *cur  = kernel_vma_head;
    while (cur != NULL) {
        if (cur->start == virt_start) {
            uint64_t total_pages = cur->size / PAGE_SIZE;
            uint64_t to_free = (antall_sider > 0ULL && antall_sider < total_pages) ? antall_sider : total_pages;
            for (uint64_t i = 0ULL; i < to_free; i++) {
                vmm_unmap_single_page(global_kernel_pml4, virt_start + (i * PAGE_SIZE), true);
            }
            if (to_free < total_pages) {
                cur->start += to_free * PAGE_SIZE;
                cur->size  -= to_free * PAGE_SIZE;
            } else {
                if (prev == NULL) kernel_vma_head = cur->next;
                else prev->next = cur->next;
                vma_free_node(cur);
            }
            return;
        }
        prev = cur;
        cur  = cur->next;
    }

    for (uint64_t i = 0ULL; i < antall_sider; i++) {
        vmm_unmap_single_page(global_kernel_pml4, virt_start + (i * PAGE_SIZE), true);
    }
}

extern uint64_t pmm_alloc_contiguous_pages(uint64_t antall_sider);
extern void     pmm_free_contiguous_pages(uint64_t start_phys, uint64_t antall_sider);

uint64_t vmm_alloker_sammenhengende_sider(uint64_t antall_sider) {
    return pmm_alloc_contiguous_pages(antall_sider);
}

void vmm_frigjor_sammenhengende_sider(uint64_t start_addr, uint64_t antall_sider) {
    pmm_free_contiguous_pages(start_addr, antall_sider);
}

bool heap_map_nye_sider(uint64_t start_vaddr, uint64_t antall_sider) {
if (!global_kernel_pml4 || start_vaddr == 0ULL || antall_sider == 0ULL) return false;
for (uint64_t i = 0ULL; i < antall_sider; i++) {
uint64_t phys = pmm_alloc_page();
if (phys == 0ULL || !vmm_map_single_page(global_kernel_pml4, start_vaddr + (i * PAGE_SIZE), phys, KERNEL_PAGE_FLAGS)) {
if (phys != 0ULL) pmm_free_page(phys);
return false;
}
}
return true;
}
int init_memory_manager_dynamic(uint64_t backbuffer_bytes_needed) {
pmm_init();
global_kernel_pml4 = vmm_create_structure();
if (!global_kernel_pml4) return -1;
uint64_t total_ram   = memory_manager_get_used_memory() + memory_manager_get_free_memory();
uint64_t total_pages = total_ram / PAGE_SIZE;
uint64_t kjerne_slutt_bytes = hent_kjerne_reserverte_sider() * PAGE_SIZE;
for (uint64_t page = 0ULL; page < total_pages; page++) {
uint64_t addr = page * PAGE_SIZE;
uint64_t flags = (addr < kjerne_slutt_bytes) ? USER_PAGE_FLAGS : KERNEL_PAGE_FLAGS;
vmm_map_single_page(global_kernel_pml4, addr, addr, flags);
}
uint32_t fb_w = vbe_info_block.width;
uint32_t fb_h = vbe_info_block.height;
uint64_t fb_phys = (uint64_t)vbe_info_block.addr;
if (fb_phys != 0ULL && fb_w > 0U && fb_h > 0U) {
uint64_t fb_bytes = (uint64_t)fb_w * (uint64_t)fb_h * 4ULL;
uint64_t fb_pages = (fb_bytes + PAGE_SIZE - 1ULL) / PAGE_SIZE;
for (uint64_t p = 0ULL; p < fb_pages; p++) {
uint64_t a = (fb_phys & ~(PAGE_SIZE - 1ULL)) + (p * PAGE_SIZE);
vmm_map_single_page(global_kernel_pml4, a, a, KERNEL_PAGE_FLAGS);
}
}
vma_search_floor = total_ram;
vma_search_floor = (vma_search_floor + PT_SPAN_BYTES - 1ULL) & ~(PT_SPAN_BYTES - 1ULL);
user_space_vaddr_base = vma_search_floor;
user_space_vaddr_top  = user_space_vaddr_base + (512ULL * 1024ULL * 1024ULL);
vma_search_floor      = user_space_vaddr_top;
uint64_t bb_bytes = backbuffer_bytes_needed;
if (bb_bytes == 0ULL && fb_w > 0U && fb_h > 0U) {
bb_bytes = (uint64_t)fb_w * (uint64_t)fb_h * 4ULL;
}
if (bb_bytes > 0ULL) {
uint64_t bb_pages = (bb_bytes + PAGE_SIZE - 1ULL) / PAGE_SIZE;
void *bb_virt = vmm_alloker_virtuelle_sider(bb_pages);
if (bb_virt != NULL) {
backbuffer_virtuell_addr = (uint64_t)(uintptr_t)bb_virt;
backbuffer_fysisk_addr   = vmm_virtuell_til_fysisk((uint64_t)(uintptr_t)global_kernel_pml4, backbuffer_virtuell_addr);
backbuffer_storrelse     = bb_pages * PAGE_SIZE;
}
}
uint64_t init_heap_pages = 256ULL;
uint64_t heap_phys = pmm_alloc_contiguous_pages(init_heap_pages);
init_paging_hardware((uint64_t)(uintptr_t)global_kernel_pml4);
if (heap_phys != 0ULL) {
init_kernel_heap(heap_phys, init_heap_pages * PAGE_SIZE);
    }
    global_shared_bridge = vmm_alloker_virtuelle_sider(1ULL);
    if (global_shared_bridge != NULL) {
        uint8_t *bp = (uint8_t *)global_shared_bridge;
        for (uint64_t i = 0ULL; i < PAGE_SIZE; i++) *(bp + i) = 0U;
}
return 0;
}
uint64_t vmm_virtuell_til_fysisk(uint64_t adresserom_cr3, uint64_t vaddr) {
uint64_t cr3 = adresserom_cr3;
if (cr3 == 0ULL) asm volatile("mov %%cr3, %0" : "=r"(cr3));
if (cr3 == 0ULL) return 0ULL;
uint64_t *pml4 = (uint64_t *)(uintptr_t)(cr3 & PHYS_ADDR_MASK);
uint64_t pml4_idx = (vaddr >> 39) & 0x1FFULL;
uint64_t pdpt_idx = (vaddr >> 30) & 0x1FFULL;
uint64_t pd_idx   = (vaddr >> 21) & 0x1FFULL;
uint64_t pt_idx   = (vaddr >> 12) & 0x1FFULL;
if ((pml4[pml4_idx] & PAGE_FLAG_PRESENT) == 0ULL) return 0ULL;
uint64_t *pdpt = (uint64_t *)(uintptr_t)(pml4[pml4_idx] & PHYS_ADDR_MASK);
if ((pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) == 0ULL) return 0ULL;
uint64_t *pd = (uint64_t *)(uintptr_t)(pdpt[pdpt_idx] & PHYS_ADDR_MASK);
if ((pd[pd_idx] & PAGE_FLAG_PRESENT) == 0ULL) return 0ULL;
uint64_t *pt = (uint64_t *)(uintptr_t)(pd[pd_idx] & PHYS_ADDR_MASK);
if ((pt[pt_idx] & PAGE_FLAG_PRESENT) == 0ULL) return 0ULL;
return (pt[pt_idx] & PHYS_ADDR_MASK) | (vaddr & 0xFFFULL);
}
void* vmm_oversett_bruker_peker(uint64_t bruker_vaddr) {
if (bruker_vaddr == 0ULL) return NULL;
uint64_t cr3 = 0ULL;
asm volatile("mov %%cr3, %0" : "=r"(cr3));
if (cr3 != 0ULL && vmm_virtuell_til_fysisk(cr3, bruker_vaddr) == 0ULL) {
return NULL;
}
return (void *)(uintptr_t)bruker_vaddr;
}
uint64_t vmm_hent_user_base_vaddr(void) {
return user_space_vaddr_base;
}
uint64_t vmm_hent_user_stack_base_vaddr(void) {
return user_space_vaddr_base + (128ULL * 1024ULL * 1024ULL);
}
uint64_t vmm_opprett_adresserom(void) {
    if (!global_kernel_pml4) return 0ULL;
    uint64_t *ny_pml4 = vmm_create_structure();
    if (!ny_pml4) return 0ULL;

    for (uint64_t i = 0ULL; i < PT_ENTRIES; i++) {
        ny_pml4[i] = global_kernel_pml4[i];
    }

    uint64_t pml4_slot = (user_space_vaddr_base >> 39) & 0x1FFULL;
    if (global_kernel_pml4[pml4_slot] & PAGE_FLAG_PRESENT) {
        uint64_t *kjerne_pdpt = (uint64_t *)(uintptr_t)(global_kernel_pml4[pml4_slot] & PHYS_ADDR_MASK);
        uint64_t *ny_pdpt = vmm_create_structure();
        if (!ny_pdpt) {
            pmm_free_page((uint64_t)(uintptr_t)ny_pml4);
            return 0ULL;
        }
        for (uint64_t d = 0ULL; d < PT_ENTRIES; d++) {
            ny_pdpt[d] = kjerne_pdpt[d];
        }
        ny_pml4[pml4_slot] = ((uint64_t)(uintptr_t)ny_pdpt) | USER_PAGE_FLAGS;

        for (uint64_t v = user_space_vaddr_base; v < user_space_vaddr_top; v += PT_SPAN_BYTES) {
            uint64_t pdpt_idx = (v >> 30) & 0x1FFULL;
            uint64_t pd_idx   = (v >> 21) & 0x1FFULL;
            if (ny_pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) {
                uint64_t *orig_pd = (uint64_t *)(uintptr_t)(kjerne_pdpt[pdpt_idx] & PHYS_ADDR_MASK);
                if (ny_pdpt[pdpt_idx] == kjerne_pdpt[pdpt_idx]) {
                    uint64_t *klonet_pd = vmm_create_structure();
                    if (!klonet_pd) return 0ULL;
                    for (uint64_t e = 0ULL; e < PT_ENTRIES; e++) klonet_pd[e] = orig_pd[e];
                    ny_pdpt[pdpt_idx] = ((uint64_t)(uintptr_t)klonet_pd) | USER_PAGE_FLAGS;
                }
                uint64_t *prosess_pd = (uint64_t *)(uintptr_t)(ny_pdpt[pdpt_idx] & PHYS_ADDR_MASK);
                prosess_pd[pd_idx] = 0ULL;
            }
        }
    }
    return (uint64_t)(uintptr_t)ny_pml4;
}

bool vmm_alloker_sider_i_adresserom(uint64_t adresserom_cr3,
uint64_t start_vaddr,
uint64_t antall_sider,
uint64_t flags) {
if (adresserom_cr3 == 0ULL || antall_sider == 0ULL) return false;
uint64_t *pml4 = (uint64_t *)(uintptr_t)(adresserom_cr3 & PHYS_ADDR_MASK);
    if (adresserom_cr3 != (uint64_t)(uintptr_t)global_kernel_pml4) {
        flags |= USER_PAGE_FLAGS;
    }
for (uint64_t i = 0ULL; i < antall_sider; i++) {
uint64_t virt_adresse = start_vaddr + (i * PAGE_SIZE);
uint64_t phys_ram = pmm_alloc_page();
if (phys_ram == 0ULL) return false;
uint8_t *rens = (uint8_t *)(uintptr_t)phys_ram;
for (uint64_t b = 0ULL; b < PAGE_SIZE; b++) rens[b] = 0U;
if (global_kernel_pml4 != NULL && pml4 != global_kernel_pml4) {
            vmm_map_single_page(global_kernel_pml4, virt_adresse, phys_ram, flags);
        }
        if (!vmm_map_single_page(pml4, virt_adresse, phys_ram, flags)) {
pmm_free_page(phys_ram);
return false;
}
}
return true;
}
uint64_t vmm_alloker_bruker_side(uint64_t adresserom_cr3) {
static uint64_t next_dyn_user_vaddr = 0ULL;
if (next_dyn_user_vaddr < user_space_vaddr_base + (64ULL * 1024ULL * 1024ULL)) {
next_dyn_user_vaddr = user_space_vaddr_base + (64ULL * 1024ULL * 1024ULL);
}
uint64_t v = next_dyn_user_vaddr;
if (!vmm_alloker_sider_i_adresserom(adresserom_cr3, v, 1ULL, USER_PAGE_FLAGS)) return 0ULL;
next_dyn_user_vaddr += PAGE_SIZE;
return v;
}
void vmm_frigjor_adresserom(uint64_t adresserom_cr3) {
    if (adresserom_cr3 == 0ULL || adresserom_cr3 == (uint64_t)(uintptr_t)global_kernel_pml4) {
        return;
    }
    uint64_t *pml4 = (uint64_t *)(uintptr_t)(adresserom_cr3 & PHYS_ADDR_MASK);
    for (uint64_t v = user_space_vaddr_base; v < user_space_vaddr_top; v += PT_SPAN_BYTES) {
        uint64_t pml4_idx = (v >> 39) & 0x1FFULL;
        uint64_t pdpt_idx = (v >> 30) & 0x1FFULL;
        uint64_t pd_idx   = (v >> 21) & 0x1FFULL;
        if ((pml4[pml4_idx] & PAGE_FLAG_PRESENT) == 0ULL) continue;
        uint64_t *pdpt = (uint64_t *)(uintptr_t)(pml4[pml4_idx] & PHYS_ADDR_MASK);
        if ((pdpt[pdpt_idx] & PAGE_FLAG_PRESENT) == 0ULL) continue;
        uint64_t *pd = (uint64_t *)(uintptr_t)(pdpt[pdpt_idx] & PHYS_ADDR_MASK);
        if (pd[pd_idx] & PAGE_FLAG_PRESENT) {
            uint64_t *pt = (uint64_t *)(uintptr_t)(pd[pd_idx] & PHYS_ADDR_MASK);
            for (uint64_t pte_idx = 0ULL; pte_idx < PT_ENTRIES; pte_idx++) {
                if (pt[pte_idx] & PAGE_FLAG_PRESENT) {
                    pmm_free_page(pt[pte_idx] & PHYS_ADDR_MASK);
                }
            }
            pmm_free_page((uint64_t)(uintptr_t)pt);
            pd[pd_idx] = 0ULL;
        }
    }
    uint64_t pml4_slot = (user_space_vaddr_base >> 39) & 0x1FFULL;
    if (pml4[pml4_slot] & PAGE_FLAG_PRESENT) {
        pmm_free_page(pml4[pml4_slot] & PHYS_ADDR_MASK);
    }
    pmm_free_page((uint64_t)(uintptr_t)pml4);
}

bool vmm_map_bruker_side(uint64_t adresserom_cr3, uint64_t vaddr) {
return vmm_alloker_sider_i_adresserom(adresserom_cr3, vaddr & ~(PAGE_SIZE - 1ULL), 1ULL, USER_PAGE_FLAGS);
}
bool vmm_opprett_dynamisk_ipc_bro(app_launch_context_t* ctx) {
    if (!ctx) return false;
    void *kbro = vmm_alloker_virtuelle_sider(1ULL);
    if (!kbro) return false;
    uint8_t *p = (uint8_t *)kbro;
    for (uint64_t i = 0ULL; i < PAGE_SIZE; i++) *(p + i) = 0U;

    uint64_t kvaddr = (uint64_t)(uintptr_t)kbro;
    if (ctx->bruker_cr3 != 0ULL) {
        uint64_t phys = vmm_virtuell_til_fysisk((uint64_t)(uintptr_t)global_kernel_pml4, kvaddr);
        uint64_t u_vaddr = user_space_vaddr_base + (480ULL * 1024ULL * 1024ULL) + ((uint64_t)ctx->thread_slot * PAGE_SIZE);
        uint64_t *upml4 = (uint64_t *)(uintptr_t)(ctx->bruker_cr3 & PHYS_ADDR_MASK);
        if (!vmm_map_single_page(upml4, u_vaddr, phys, USER_PAGE_FLAGS)) {
            vmm_frigjor_virtuelle_sider(kbro, 1ULL);
            return false;
        }
        ctx->delt_bro_bruker_virtuell = u_vaddr;
    } else {
        ctx->delt_bro_bruker_virtuell = kvaddr;
    }

    ctx->delt_bro_kjerne_ptr = kbro;
    if (global_shared_bridge == NULL) global_shared_bridge = kbro;
    return true;
}

uint64_t vmm_alloker_bruker_heap_blokk(uint64_t adresserom_cr3, uint64_t bytes) {
    if (adresserom_cr3 == 0ULL || bytes == 0ULL) return 0ULL;
    static uint64_t next_uheap_vaddr = 0ULL;
    if (next_uheap_vaddr < user_space_vaddr_base + (320ULL * 1024ULL * 1024ULL)) {
        next_uheap_vaddr = user_space_vaddr_base + (320ULL * 1024ULL * 1024ULL);
    }
    uint64_t pages = (bytes + PAGE_SIZE - 1ULL) / PAGE_SIZE;
    uint64_t start = next_uheap_vaddr;
    if (!vmm_alloker_sider_i_adresserom(adresserom_cr3, start, pages, USER_PAGE_FLAGS)) {
        return 0ULL;
    }
    next_uheap_vaddr += pages * PAGE_SIZE;
    return start;
}

void vmm_frigjor_bruker_heap_blokk(uint64_t adresserom_cr3, uint64_t vaddr) {
    (void)adresserom_cr3;
    (void)vaddr;
}
