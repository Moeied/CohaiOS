/* =======================================================================
 * FILE: Kernel/Include/pic.h
 * DESCRIPTION: Programmable Interrupt Controller (PIC 8259A) Interface.
 * ======================================================================= */
#ifndef PIC_H
#define PIC_H

#include <stdint.h>

/* Offisielle I/O-porter for Master og Slave PIC */
#define PIC1_COMMAND    0x20
#define PIC1_DATA       0x21
#define PIC2_COMMAND    0xA0
#define PIC2_DATA       0xA1

/* Flytt maskinvareavbruddene unna CPU-unntakene (0x00 - 0x1F) */
#define PIC_MASTER_OFFSET 0x20 /* IRQ 0-7 blir INT 0x20 - 0x27 */
#define PIC_SLAVE_OFFSET  0x28 /* IRQ 8-15 blir INT 0x28 - 0x2F */

/* Initialiserer PIC-maskinvaren og remapper vektorene */
void pic_remap(void);

/* Forteller PIC-en at avbruddet er ferdig håndtert (End of Interrupt) */
void pic_send_eoi(uint8_t irq);

#endif /* PIC_H */
