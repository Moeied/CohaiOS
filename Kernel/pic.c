/* =======================================================================
 * FILE: Kernel/Memory/pic.c
 * DESCRIPTION: Remaps the 8259A PIC vectors using uniform I/O headers.
 * ======================================================================= */
#include "pic.h"
#include "generell_io.h" /* 👑 Unifisert HAL */

void pic_remap(void) {
    uint8_t mask1 = inb(PIC1_DATA);
    uint8_t mask2 = inb(PIC2_DATA);

    outb(PIC1_COMMAND, 0x11);
    outb(PIC2_COMMAND, 0x11);

    outb(PIC1_DATA, PIC_MASTER_OFFSET);
    outb(PIC2_DATA, PIC_SLAVE_OFFSET);

    outb(PIC1_DATA, 0x04);
    outb(PIC2_DATA, 0x02);

    outb(PIC1_DATA, 0x01);
    outb(PIC2_DATA, 0x01);

    /* Beholdes lukket her, overstyres kontrollert i starter.c */
    outb(PIC1_DATA, mask1);
    outb(PIC2_DATA, mask2);
}

void pic_send_eoi(uint8_t irq) {
    if (irq >= 8) {
        outb(PIC2_COMMAND, 0x20);
    }
    outb(PIC1_COMMAND, 0x20);
}
