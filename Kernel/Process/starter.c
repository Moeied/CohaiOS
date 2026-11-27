/*
 * FILE: Kernel/Process/starter.c
 * DESCRIPTION: Hovedoppstart for CohaiOS-kjernen.
 */
#include <stdint.h>
#include <stdbool.h>
#include "audio_manager.h"
#include "network_manager.h"
#include "media_manager.h"

/* =======================================================================
 * PRODUKSJONS-PORTALER: ATOMISK INTEGRASJON AV MODUL 1 - 6
 * ======================================================================= */
extern void init_gdt_tss(void);
extern void init_idt_core(void);
extern void pic_remap(void);
extern void init_pit(uint32_t frekvens);
extern int init_memory_manager_dynamic(uint64_t bytes);
extern void init_vbe_driver_module_core(void);
extern void init_display_v2_core(void);
extern void vga_backbuffer_clear(uint32_t color);
extern void window_manager_render_system(void);
extern void init_rtl8139_network_driver(void);

/* Input manager, Window manager og periferidrivere */
extern int  input_manager_init_core(void);
extern int  window_manager_init_core(void);
extern void keyboard_manager_init(void);
extern void mouse_driver_init(void);
extern int  init_scheduler_core(void);

/* Storage & Filesystem */
extern int  init_ata_driver_core(void);
extern int init_pci_storage_drivers(void);
extern int  init_disk_manager_core(void);

/* Audio subsystem (Plug & Play drivere med automatisk prioritering) */
extern void init_sb16_audio_driver(void);
extern void init_ac97_audio_driver(void);

/* Media manager */
extern void init_media_manager(void);

/* Prosesssubsystemet */
extern void init_process_manager(void);

/* Det ekte operativsystem-hjertet i kernel.c */
extern void kernel_main_loop(void);

extern uint32_t vbe_info_block[];

static inline void starter_outb(uint16_t port, uint8_t val) {
    asm volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

/* =======================================================================
 * LIVE KERNEL EXECUTION ENTRY
 * ======================================================================= */
void starter_init(void) {
    __asm__ volatile("cli");

    /* 1. CPU, GDT, IDT og PIC-avbruddskonfigurasjon */
    init_gdt_tss();
    init_idt_core();
    pic_remap();

    /* 2. Vekk prosessbehandleren først */
    init_process_manager();

    /* Klargjør input-distributøren */
    input_manager_init_core();

    /* Åpne maskene (Timer, Tastatur, Kaskade, Mus) */
    starter_outb(0x21, 0xF8);
    starter_outb(0xA1, 0xEF);
    init_pit(100);

    /* 3. Minne- og grafikkmotor */
    uint32_t dimensions = vbe_info_block[0];
    uint16_t current_width  = (uint16_t)(dimensions & 0xFFFF);
    uint16_t current_height = (uint16_t)((dimensions >> 16) & 0xFFFF);
    if (current_width == 0)  current_width = 800;
    if (current_height == 0) current_height = 600;

    uint64_t backbuffer_bytes = (uint64_t)current_width * (uint64_t)current_height * sizeof(uint32_t);
    init_memory_manager_dynamic(backbuffer_bytes);

    init_vbe_driver_module_core();
    init_display_v2_core();

    window_manager_init_core();

    /* 4. Initialiser de fysiske input-enhetene */
    keyboard_manager_init();
    mouse_driver_init();

    /* 5. Storage & Filesystem */
    init_ata_driver_core();
    init_pci_storage_drivers();
    init_disk_manager_core();

    /* 6. Lydsystem: Sjefen (LIBAUDIO.ELF) + fagbiblioteker (AUD_*.ELF),
     *    deretter SB16 fallback og Intel AC'97 PCI (tar over hvis til stede) */
    audio_manager_init();
    init_sb16_audio_driver();
    init_ac97_audio_driver();

    /* 6.2 Media manager */
    init_media_manager();
    /* 6.5 Nettverkssystem: LIBNET.ELF + Realtek RTL8139 PCI (starter DHCP) */
    network_manager_init();
    init_rtl8139_network_driver();

    /* 7. Initialiser scheduleren (Tråd 0 og Tråd 3 klargjøres i den lenkede listen) */
    init_scheduler_core();

    /* 8. Start skrivebordsbildet */
    vga_backbuffer_clear(0xFF000055);
    window_manager_render_system();
}

