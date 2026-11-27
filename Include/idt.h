/* idt.h - 64-bit Long Mode */
#ifndef IDT_H
#define IDT_H

#include <stdint.h>

/* 64-bit IDT Gate struktur (16 bytes per oppføring) */
struct idt_entry_struct {
    uint16_t isr_low;       /* Bits 0..15 av avbruddsfunksjonens adresse */
    uint16_t selector;      /* Kodesegment-velger fra GDT (0x08 for Kernel CS) */
    uint8_t  ist;           /* Interrupt Stack Table offset (0 = standard) */
    uint8_t  flags;         /* Tilgangsflagg (Inkluderer DPL / Ring-nivå) */
    uint16_t isr_mid;       /* Bits 16..31 av avbruddsfunksjonens adresse */
    uint32_t isr_high;      /* Bits 32..63 av avbruddsfunksjonens adresse */
    uint32_t reserved;      /* Skal alltid være 0 */
} __attribute__((packed));

/* 64-bit IDT-deskriptor (10 bytes totalt) */
struct idt_descriptor_struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

/* 64-bit Register-ramme som matches 1:1 av PUSH_ALL_REGS i isr_vectors.asm */
typedef struct registers {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rdi, rsi, rbp, rbx, rdx, rcx, rax;
    uint64_t error_code;
    uint64_t rip, cs, rflags, rsp, ss;
} __attribute__((packed)) registers_t;

extern struct idt_descriptor_struct idt_desc;

void idt_set_gate(uint8_t vector, uint64_t isr_address, uint16_t segment_selector, uint8_t flags);
int init_idt_core(void);

#endif
