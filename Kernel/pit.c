/* =======================================================================
 * FILE: Kernel/pit.c
 * DESCRIPTION: Programmable Interrupt Timer (PIT 8253/8244) Driver.
 *              Calibrates hardware Channel 0 frequency targets using high-
 *              precision square-wave dividers, tracks incremental system
 *              uptime ticks, and broadcasts periodic wake-up signals
 *              directly to the window composition rendering layers.
 * DEPENDENCIES: scheduler.h
 * ======================================================================= */

#include <stdint.h>
#include <stdbool.h>
#include "scheduler.h"
#include "generell_io.h"

/* Architectural PIT I/O Port Definitions */
#define PIT_COMMAND_PORT   0x43
#define PIT_CHANNEL_0_PORT 0x40
#define PIT_BASE_FREQUENCY 1193182

/* Global volatile tick container maintaining incremental system operational lifetime */
volatile uint64_t system_ticks = 0;

/* External graphics layer update flag exported by the core window environment */
extern volatile bool window_manager_needs_update;

/* Forward declaration for standard kernel I/O utilities located in kernel.c */
static inline void pit_outb(uint16_t port, uint8_t val) {
    asm volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

/* =======================================================================
 * HARDWARE CALIBRATION INTERFACE ROUTINE
 * ======================================================================= */

/**
 * @brief Programs the physical PIT hardware timer chip to pulse at a specific frequency.
 * @details Configures Channel 0 using a standard 16-bit divisor ratio to trigger
 *          hardware IRQ0 interrupts at balanced intervals (e.g., 100 Hz / every 10ms).
 *
 * @param frekvens Requested interrupt pulse rate target mapped in Hertz.
 */
void init_pit(uint32_t frekvens) {
    if (frekvens == 0) return;

    /* 1. Compute the accurate 16-bit hardware divisor matching requested target constraints */
    uint32_t divisor = PIT_BASE_FREQUENCY / frekvens;

    /* 2. Deploy command byte profile to PIT Mode Register Port (0x43):
     * Bits 7-6 = 00: Select Counter Channel 0
     * Bits 5-4 = 11: Access Mode: Read/Write Low Byte then High Byte (LSB/MSB)
     * Bits 3-1 = 011: Mode 3 (Square Wave Generator - ideal for periodic ticks)
     * Bit 0    = 0: Binary counter execution layout
     * Combined hex value = 0x36
     */
    pit_outb(PIT_COMMAND_PORT, 0x36);

    /* 3. Stream the calculated divisor split cleanly across Low-Byte and High-Byte channels */
    pit_outb(PIT_CHANNEL_0_PORT, (uint8_t)(divisor & 0xFF));        /* Write LSB (Least Significant Byte) */
    pit_outb(PIT_CHANNEL_0_PORT, (uint8_t)((divisor >> 8) & 0xFF)); /* Write MSB (Most Significant Byte) */
}

/* =======================================================================
 * ASYNCHRONOUS ASSEMBLED TIMING PIPELINE PLUG
 * ======================================================================= */

/**
 * @brief High-level C interrupt processing stub invoked sequentially by IRQ0.
 * @details Increments atomic system uptime counters and force-notifies the
 *          central graphics loop that backbuffer refresh flushes are due.
 * @note Linked externally via low-level handlers residing inside isr_vectors.asm.
 */
void local_timer_stub(void) {
    system_ticks++;

    if (system_ticks % 100 == 0) {
        while ((inb(0x3F8 + 5) & 0x20) == 0);
        outb(0x3F8, '.');
    }

    /* 👑 THE VISUAL CURE:
     * Broadcast continuous update signals targeting desktop composition layers.
     * This wakes up the kernel main loop and flushes the retro desktop graphics
     * out of RAM and straight onto the hardware monitor display screen! */
    window_manager_needs_update = true;
}
