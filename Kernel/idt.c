/* =======================================================================
 * FILE: Kernel/idt.c
 * DESCRIPTION: 64-bit Interrupt Descriptor Table (IDT) System Management.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "idt.h"

extern void gpf_handler_asm(void);
extern void page_fault_handler_asm(void);
extern void timer_irq_handler_asm(void);
extern void keyboard_irq_handler_asm(void);
extern void mouse_irq_handler_asm(void);
extern void sys_call_handler_asm(void);
extern void spurious_irq_handler_asm(void);

volatile bool nytt_tastetrykk = false;
volatile uint8_t siste_scancode = 0;

struct idt_entry_struct idt[256] __attribute__((aligned(16)));
struct idt_descriptor_struct idt_desc;

void idt_set_gate(uint8_t vector, uint64_t isr_address, uint16_t segment_selector, uint8_t flags) {
    idt[vector].isr_low   = (uint16_t)(isr_address & 0xFFFFULL);
    idt[vector].selector  = segment_selector;
    idt[vector].ist       = 0;
    idt[vector].flags     = flags;
    idt[vector].isr_mid   = (uint16_t)((isr_address >> 16) & 0xFFFFULL);
    idt[vector].isr_high  = (uint32_t)((isr_address >> 32) & 0xFFFFFFFFULL);
    idt[vector].reserved  = 0;
}

int init_idt_core(void) {
    uint8_t *ptr = (uint8_t *)&idt;
    for (size_t i = 0; i < sizeof(idt); i++) {
        ptr[i] = 0;
    }

    for (uint8_t i = 0; i < 32; i++) {
        idt_set_gate(i, (uint64_t)(uintptr_t)gpf_handler_asm, 0x08, 0x8E);
    }

    idt_set_gate(13, (uint64_t)(uintptr_t)gpf_handler_asm,        0x08, 0x8E);
    idt_set_gate(14, (uint64_t)(uintptr_t)page_fault_handler_asm, 0x08, 0x8E);
    idt[14].ist = 1;
    idt[8].ist  = 1;

    for (uint8_t i = 32; i < 48; i++) {
        idt_set_gate(i, (uint64_t)(uintptr_t)spurious_irq_handler_asm, 0x08, 0x8E);
    }

    idt_set_gate(32, (uint64_t)(uintptr_t)timer_irq_handler_asm,    0x08, 0x8E);
    idt_set_gate(33, (uint64_t)(uintptr_t)keyboard_irq_handler_asm, 0x08, 0x8E);
    idt_set_gate(44, (uint64_t)(uintptr_t)mouse_irq_handler_asm,    0x08, 0x8E);

    idt_set_gate(0x80, (uint64_t)(uintptr_t)sys_call_handler_asm, 0x08, 0xEF);

    idt_desc.limit = sizeof(idt) - 1;
    idt_desc.base  = (uint64_t)(uintptr_t)&idt;

    __asm__ volatile("lidt %0" : : "m"(idt_desc));

    return 1;
}
