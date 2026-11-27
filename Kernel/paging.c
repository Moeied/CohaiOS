/* ------------------------------------------------------------------
 * paging.c – 32‑bit page‑on‑demand with bitmap (self‑contained)
 *
 * This file contains:
 *   • A bitmap that tracks which physical frames are free/used.
 *   • Page‑table allocation helpers.
 *   • An init routine that builds an identity‑mapped root table
 *     and turns on paging.
 *   • A very small page‑fault handler that allocates a frame
 *     the first time it is accessed.
 *
 * The code is intentionally simple – it demonstrates the core idea
 * without relying on any external libraries or complex abstractions.
 * ------------------------------------------------------------------ */
#include <stdint.h>
#include <stddef.h>
#include <string.h>

/* ------------------------------------------------------------------
 * Constants & helpers
 * ------------------------------------------------------------------ */
#define PAGE_SIZE          4096UL            /* bytes per page      */
#define ENTRIES_PER_PT     1024UL            /* entries in a PT      */

/* Page‑table entry (PTE) flags – 32‑bit */
#define PTE_PRESENT   0x001
#define PTE_WRITABLE  0x002
#define PTE_USER      0x004
#define PTE_PWT       0x008
#define PTE_PCD       0x010
#define PTE_ACCESSED  0x020
#define PTE_DIRTY     0x040
#define PTE_PAT       0x080
#define PTE_GLOBAL    0x100

/* ------------------------------------------------------------------
 * Bitmap helpers – one bit per 4 KiB page.
 * ------------------------------------------------------------------ */
static inline void bitmap_set(uint8_t *bitmap, uint32_t index)
{
    /* Mark the 'index' page as used by setting its bit. */
    bitmap[index >> 3] |= (1U << (index & 7));
}

static inline int bitmap_test(const uint8_t *bitmap, uint32_t index)
{
    /* Return non‑zero if the bit for this page is set (used). */
    return !!(bitmap[index >> 3] & (1U << (index & 7)));
}

/* ------------------------------------------------------------------
 * Global data
 * ------------------------------------------------------------------ */

/*
 * Linker‑symbol – start of the bitmap in low RAM.
 *
 * The linker script places a section called .bitmap at this address,
 * so we can refer to it here without defining any array ourselves.
 */
extern uint8_t _bitmap_start[];

/* Pointers that are initialised by init_paging() */
static uint32_t *g_page_tables = NULL;   /* root page‑table (identity mapped) */
static uint8_t  *g_bitmap      = NULL;   /* bitmap of physical frames */

/*
 * Simple structure to keep the total number of pages.
 * In a real kernel this would be filled from BIOS/UEFI info.
 */
struct phys_mem_mgr {
    uint32_t total_pages;
};

static struct phys_mem_mgr g_phys;

/* ------------------------------------------------------------------
 * Physical memory manager
 * ------------------------------------------------------------------ */

/**
 * @brief Allocate one free physical frame.
 *
 * Scans the bitmap for an unset bit, marks it used and returns the
 * corresponding linear address.  If no free frame exists, this
 * function loops forever (panic behaviour).
 *
 * @return uint32_t Physical address of the allocated frame.
 */
static uint32_t alloc_frame(void)
{
    for (uint32_t i = 0; i < g_phys.total_pages; ++i) {
        if (!bitmap_test(g_bitmap, i)) {
            bitmap_set(g_bitmap, i);
            return i * PAGE_SIZE;
        }
    }
    /* Out of memory – spin forever. */
    while (1) ;
}

/* ------------------------------------------------------------------
 * Page‑table helpers
 * ------------------------------------------------------------------ */

/**
 * @brief Return a pointer to the PTE at 'index' in 'pt'.
 *
 * @param pt   Pointer to the page table (array of 32‑bit entries).
 * @param idx  Index within that table.
 * @return uint32_t* Address of the PTE.
 */
static inline uint32_t *pte_addr(uint32_t *pt, int idx)
{
    return &pt[idx];
}

/**
 * @brief Get or create a child page table for 'index'.
 *
 * If the PDE at 'index' is not present, this function allocates
 * a new physical frame, zero‑initialises it, and updates the PDE.
 *
 * @param parent_pt Pointer to the parent page table (usually root).
 * @param index     Index of the desired child PT within the parent.
 * @return uint32_t* Pointer to the child page table in virtual memory.
 */
static uint32_t *get_or_create_pt(uint32_t *parent_pt, int index)
{
    uint32_t entry = parent_pt[index];

    if (!(entry & PTE_PRESENT)) {
        /* Allocate a new frame for the child PT. */
        uint32_t new_phys = alloc_frame();
        parent_pt[index] = new_phys | PTE_PRESENT | PTE_WRITABLE;
        memset((void *)new_phys, 0, PAGE_SIZE);
    }
    return (uint32_t *)(parent_pt[index] & ~0xFFFUL);   /* mask flags */
}

/**
 * @brief Allocate a new page table and return its virtual address.
 *
 * The function allocates one frame, zero‑initialises it,
 * and returns the linear address of that frame (which is also
 * usable as a page table pointer because we use identity mapping).
 *
 * @return uint32_t* Pointer to the newly allocated page table.
 */
static uint32_t *alloc_pt(void)
{
    uint32_t phys = alloc_frame();
    return (uint32_t *)phys;
}

/* ------------------------------------------------------------------
 * Paging initialisation
 * ------------------------------------------------------------------ */

/**
 * @brief Initialise paging with a bitmap and identity‑mapped root.
 *
 * Parameters:
 *   memory_size_kb – Total physical RAM in kilobytes.
 *
 * The routine does the following:
 *   1. Builds the bitmap (one bit per page).
 *   2. Allocates a root page table and maps the first 32 KiB
 *      for demo purposes, marking those pages as used.
 *   3. Loads CR3 with the root PT address and sets PG & PE bits
 *      in CR0 to enable paging.
 *
 * @param memory_size_kb Total physical memory size in KB.
 */
void init_paging(uint32_t memory_size_kb)
{
    /* ---- 1️⃣ Build bitmap ----------------------------------- */
    g_phys.total_pages = (memory_size_kb * 1024UL) / PAGE_SIZE;
    uint32_t bm_bytes   = (g_phys.total_pages + 7) >> 3;   /* round up */

    g_bitmap = _bitmap_start;          /* linker‑symbol becomes our pointer */
    memset(g_bitmap, 0, bm_bytes);     /* all pages free at start */

    /* ---- 2️⃣ Root page table --------------------------------- */
    g_page_tables = alloc_pt();        /* identity mapped root PT */

    /* ---- 3️⃣ Map first 32 KiB (for demo) ------------------- */
    for (int i = 0; i < 8; ++i) {      /* 8 pages × 4 KiB = 32 KiB */
        g_page_tables[i] = i * PAGE_SIZE | PTE_PRESENT | PTE_WRITABLE;
        bitmap_set(g_bitmap, i);       /* mark these frames used */
    }

    /* ---- 4️⃣ Load CR3 and enable paging --------------------- */
    asm volatile ("mov %0, %%cr3" : : "r"(g_page_tables));
    uint32_t cr0;
    asm volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000001;   /* PG=1 + PE=1 */
    asm volatile ("mov %0, %%cr0" :: "r"(cr0));
}

/* ------------------------------------------------------------------
 * Page‑fault handler (very small demo)
 * ------------------------------------------------------------------ */

/**
 * @brief Handle a page fault by allocating the required frame.
 *
 * The function parses the faulting linear address to locate
 * the PDE and PTE.  If either is missing, it allocates the
 * necessary page table or frame, sets the entry as present
 * and writable, and updates the bitmap accordingly.
 *
 * @param fault_addr  Linear address that caused the fault.
 * @param error_code  Error code from the CPU (not used here).
 */
void page_fault_handler(uint32_t fault_addr, uint32_t error_code)
{
    /* Extract indices for PDE & PTE. */
    int pde_idx = (fault_addr >> 22) & 0x3FF;
    int pte_idx = (fault_addr >> 12) & 0x3FF;

    uint32_t *pde = g_page_tables + pde_idx;

    /* Create a child PT if needed. */
    if (!(*pde & PTE_PRESENT)) {
        uint32_t new_pt_phys = alloc_frame();
        *pde = new_pt_phys | PTE_PRESENT | PTE_WRITABLE;
        memset((void *)new_pt_phys, 0, PAGE_SIZE);
    }

    /* Now get the PTE within that PT. */
    uint32_t *pte = (uint32_t *)(*pde & ~0xFFFUL) + pte_idx;

    if (!(*pte & PTE_PRESENT)) {
        uint32_t new_frame = alloc_frame();
        *pte = new_frame | PTE_PRESENT | PTE_WRITABLE;
        bitmap_set(g_bitmap, new_frame / PAGE_SIZE);
    }
}

/* ------------------------------------------------------------------
 * Demo main (entry point for a simple kernel)
 * ------------------------------------------------------------------ */

/*
 * In a real bootloader the entry symbol would be `_start`.
 * For this example we expose a normal `main` that can be called
 * from a stub.
 */
int main(void)
{
    /* Pretend we have 64 MiB of RAM → 65536 KiB. */
    init_paging(65536);

    /* Trigger a page fault by writing to an unmapped address
     *       (4 MiB). The handler will allocate the frame on demand. */
    uint32_t *ptr = (uint32_t *)0x400000;   /* 4 MiB linear address */
    *ptr = 42;

    /* Verify that it worked. */
    if (*ptr == 42) {
        /* Success – in a real kernel you might set a flag or print. */
    }

    return 0;
}
