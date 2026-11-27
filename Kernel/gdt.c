/* =======================================================================
 * FILE: Kernel/gdt.c
 * DESCRIPTION: 100% Dynamisk og fremtidssikker 64-bit GDT & TSS for CohaiOS.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "gdt.h"

/* 64-bit GDT Standard Segmenter (L-bit = 1, D-bit = 0 på Code-segmentene) */
#define GDT_NULL      0x0000000000000000ULL
#define GDT_KERNEL_CS 0x00AF9A000000FFFFULL  /* Ring 0 64-bit Code */
#define GDT_KERNEL_DS 0x00CF92000000FFFFULL  /* Ring 0 Data */
#define GDT_USER_CS   0x00AFFA000000FFFFULL  /* Ring 3 64-bit Code */
#define GDT_USER_DS   0x00CFF2000000FFFFULL  /* Ring 3 Data */

/* Dynamisk allokert 64-byte aligned GDT-buffer (ingen fast fysisk adresse!) */
static uint64_t gdt_storage[16] __attribute__((aligned(64)));
volatile uint64_t* gdt_table = NULL;

static uint8_t ist1_fault_stack[16384] __attribute__((aligned(16)));
volatile struct tss_entry_struct tss_hardware_block __attribute__((aligned(16)));

/* 64-bit GDTR registerpakke (10 bytes: 2 byte limit + 8 byte base) */
static struct {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed)) GDT_R_DESC;

uint32_t gdt_hent_naavaerende_entries(void) {
    uint16_t hardware_limit = 0;
    asm volatile("sgdt %0" : "=m"(hardware_limit));
    return (uint32_t)(hardware_limit + 1) / sizeof(uint64_t);
}

int init_gdt_tss(void) {
    gdt_table = gdt_storage;

    /* 1. Fyll ut basis-segmentene */
    gdt_table[0] = GDT_NULL;
    gdt_table[1] = GDT_KERNEL_CS;
    gdt_table[2] = GDT_KERNEL_DS;
    gdt_table[3] = GDT_USER_CS;
    gdt_table[4] = GDT_USER_DS;

    /* 2. Pakk 64-bit maskinvare-TSS inn i GDT-indeks 5 og 6 (16 bytes totalt) */
    uint64_t base  = (uint64_t)(uintptr_t)&tss_hardware_block;
    uint32_t limit = sizeof(struct tss_entry_struct) - 1;

    uint64_t tss_low = 0;
    tss_low |= ((uint64_t)(limit & 0xFFFF));
    tss_low |= ((base & 0xFFFFULL) << 16);
    tss_low |= ((base & 0xFF0000ULL) << 16);
    tss_low |= (0x89ULL << 40); /* Present | Ring 0 DPL | 64-bit TSS (Available) */
    tss_low |= ((uint64_t)((limit >> 16) & 0xF) << 48);
    tss_low |= ((base & 0xFF000000ULL) << 32);

    uint64_t tss_high = (base >> 32);

    gdt_table[5] = tss_low;
    gdt_table[6] = tss_high;

    /* 3. Konfigurer 64-bit GDTR-beskriveren (7 entries * 8 bytes = 56 bytes) */
    uint32_t oppstart_entries = 7;
    GDT_R_DESC.limit = (oppstart_entries * sizeof(uint64_t)) - 1;
    GDT_R_DESC.base  = (uint64_t)(uintptr_t)gdt_table;

    /* 4. Last GDT risikofritt inn via en ren minne-operand ("m") */
    asm volatile("lgdt %0" : : "m"(GDT_R_DESC));

    /* 5. Tving frem pipeline-flush via lretq og synkroniser datasegmentregistrene */
    asm volatile(
        "pushq $0x08\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n\t"
        "1:\n\t"
        "movw $0x10, %%ax\n\t"
        "movw %%ax, %%ds\n\t"
        "movw %%ax, %%es\n\t"
        "movw %%ax, %%fs\n\t"
        "movw %%ax, %%gs\n\t"
        "movw %%ax, %%ss\n\t"
        : : : "rax", "memory"
    );

    /* 6. Initialiser 64-bit TSS-dataradene */
    uint8_t *tss_bytes = (uint8_t *)&tss_hardware_block;
    for (size_t i = 0; i < sizeof(struct tss_entry_struct); i++) tss_bytes[i] = 0;

    uint64_t kjerne_stakk_avbrudd;
    asm volatile("mov %%rsp, %0" : "=r"(kjerne_stakk_avbrudd));

    tss_hardware_block.rsp0       = kjerne_stakk_avbrudd;
    tss_hardware_block.ist1       = (uint64_t)(uintptr_t)(ist1_fault_stack + sizeof(ist1_fault_stack));
    tss_hardware_block.iomap_base = sizeof(struct tss_entry_struct);

    /* 7. Mount oppgave-registeret (TR) i CPU-en (indeks 5 * 8 = 0x28) */
    asm volatile("ltr %%ax" : : "a"((uint16_t)0x28));

    return 1;
}
