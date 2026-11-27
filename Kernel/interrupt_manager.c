/* =======================================================================
 * FILE: Kernel/interrupt_manager.c
 * DESCRIPTION: High-level 64-bit C-side Interrupt and Exception Diagnostics.
 *              👑 UPGRADED BY PLAN: Støtter hel-dynamisk 64-bit stakkvekst via MMU!
 * ======================================================================= */

#include "idt.h"
#include "memory_manager.h"
#include "display_manager.h"
#include "scheduler.h"
#include "generell_io.h"
#include <stdint.h>
#include <stdbool.h>

static void kjerne_print_feil(const char *message, uint64_t rip) {
    (void)rip;
    const char* p = message;
    while (*p) {
        while ((inb(0x3F8 + 5) & 0x20) == 0);
        outb(0x3F8, (uint8_t)*p++);
    }
    while ((inb(0x3F8 + 5) & 0x20) == 0);
    outb(0x3F8, '\n');
    draw_status_lamp(0, 0xFF0000);
}

void gpf_handler_c(registers_t *regs) {
    kjerne_print_feil("!! GENERAL PROTECTION FAULT (INT 13) !!", regs->rip);
    while (1) {
        asm volatile("cli; hlt");
    }
}

/* =======================================================================
 * 👑 HEL-DYNAMIC 64-BIT PAGE FAULT DISPATCHER ENGINE (INT 14)
 * ======================================================================= */
void page_fault_handler_c(registers_t *regs) {
    uint64_t faulting_address;

    /* 1. Hent den nøyaktige 64-bits feilende minneadressen fra CR2 */
    asm volatile("mov %%cr2, %0" : "=r" (faulting_address));

    /* 2. Sjekk om feilen skyldes en side som ikke er tilstede (Bit 0 == 0) */
    if (!(regs->error_code & 1ULL)) {
        extern uint64_t scheduler_hent_gjeldende_vstack_bottom(void);
        extern void     scheduler_oppdater_gjeldende_vstack_bottom(uint64_t ny_bunn);

        uint64_t vstack_bunn = scheduler_hent_gjeldende_vstack_bottom();

        extern bool vmm_alloker_sider_i_adresserom(uint64_t cr3, uint64_t vaddr, uint64_t sider, uint64_t flags);
        uint64_t maks_dynamisk_stakk = 4ULL * 1024ULL * 1024ULL;
        bool er_stakk_vekst = (vstack_bunn > maks_dynamisk_stakk) &&
        (faulting_address < vstack_bunn) &&
        (faulting_address >= (vstack_bunn - maks_dynamisk_stakk));

        if (er_stakk_vekst) {
            uint64_t active_pml4;
            asm volatile("mov %%cr3, %0" : "=r" (active_pml4));

            uint64_t feilende_side_bunn = faulting_address & ~((uint64_t)PAGE_SIZE - 1ULL);
            uint64_t antall_sider = (vstack_bunn - feilende_side_bunn) / PAGE_SIZE;
            if (antall_sider == 0) antall_sider = 1ULL;

            if (!vmm_alloker_sider_i_adresserom(active_pml4, feilende_side_bunn, antall_sider, KERNEL_PAGE_FLAGS)) {
                kjerne_print_feil("KERNEL PANIC: Out of physical memory during dynamic stack growth!", regs->rip);
                while (1) { asm volatile("cli; hlt"); }
            }

            scheduler_oppdater_gjeldende_vstack_bottom(feilende_side_bunn);
            return;
        }
    }

    kjerne_print_feil("FATAL PAGE FAULT: Privilege Violation or Out of Bounds!", regs->rip);
    while (1) {
        asm volatile("cli; hlt");
    }
}
