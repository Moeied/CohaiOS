/* =======================================================================
 * FILE: Include/gdt.h
 * DESCRIPTION: 64-bit Global Descriptor Table and Task State Segment Prototypes.
 * ======================================================================= */
#ifndef GDT_H
#define GDT_H

#include <stdint.h>

/* Definisjon av 64-bit x86_64 Task State Segment (TSS) maskinvare-layout (104 bytes) */
struct tss_entry_struct {
    uint32_t reserved0;
    uint64_t rsp0;       /* Kjerne-stakk peker som lastes ved privilegieskifte (Ring 3 -> Ring 0) */
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
} __attribute__((packed));

/* Initialiserer delsystemet og aktiverer segment-grensene */
int init_gdt_tss(void);

#endif /* GDT_H */
