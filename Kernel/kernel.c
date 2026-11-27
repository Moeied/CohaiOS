/* =======================================================================
 * FILE: Kernel/kernel.c
 * DESCRIPTION: Core kernel entry - With Atomic Graphic Sections.
 *              Bruker egne minnesider for selvstendige programmer (uten heap).
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "starter.h"
#include "generell_io.h"
#include "program_loader.h"
#include "memory_manager.h"
#include "binfmt_elf.h"
#include "lib_loader.h"
#include "libmem.h"
#include "StatusPanel.h"
#include "window_manager.h"

/* Global funksjonstabell for det dynamiske minnebiblioteket */
libmem_interface_t* sys_mem = NULL;

extern void     memory_manager_sett_bios_grense(uint64_t total_bytes);
extern uint8_t* disk_read_program_pages(const char* filename, uint32_t* out_pages);
extern bool     load_and_prepare_program_pages(uint8_t* fil_raw_buffer, uint32_t buffer_pages, app_launch_context_t* ctx);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);
extern void process_handle_pending_launch(void);
void kernel_main_loop(void);

void kernel_main(uint32_t bios_ram_bytes) {
    /* 1. Registrer fysisk RAM-grense */
    memory_manager_sett_bios_grense(bios_ram_bytes);

    /* 2. Initialiser Dual 8259A PIC */
    outb(0x20, 0x11);
    outb(0xA0, 0x11);
    outb(0x21, 0x20);
    outb(0xA1, 0x28);
    outb(0x21, 0x04);
    outb(0xA1, 0x02);
    outb(0x21, 0x01);
    outb(0xA1, 0x01);

    outb(0x21, 0xFF);
    outb(0xA1, 0xFF);

    /* 3. Bygg maskinvare-grunnmuren og klargjør scheduleren */
    starter_init();

    /* 4. Hent dynamisk standardbibliotek for minne og kjør verifikasjonstest */
    sys_mem = (libmem_interface_t*)lib_loader_hent_bibliotek("libmem", sizeof(libmem_interface_t));
    cohai_desktop.status_panel_widget = status_panel_load("/Config/STATUS.CFG");

    /* 5. Last og klargjør DESKTOP.ELF synkront via egne minnesider (uten kjerneheap) */
    uint32_t desktop_pages = 0;
    uint8_t* desktop_bytes = disk_read_program_pages("/Programs/DESKTOP.ELF", &desktop_pages);
    if (desktop_bytes != NULL) {
        app_launch_context_t ctx = {0};
        ctx.full_sokesti        = "/Programs/DESKTOP.ELF";
        ctx.ren_filnavn         = "DESKTOP.ELF";
        ctx.vindustittel        = "Desktop";
        ctx.thread_slot         = 1;
        ctx.is_privileged       = true;
        ctx.delt_bro_kjerne_ptr = NULL;

        load_and_prepare_program_pages(desktop_bytes, desktop_pages, &ctx);
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)desktop_bytes, (uint64_t)desktop_pages);
    }

    /* 6. Åpne I/O-slusene i PIC (Timer, Tastatur, Kaskade, Mus) uten å lukke driver-IRQ-er */
    outb(0x21, inb(0x21) & 0xF8);
    outb(0xA1, inb(0xA1) & 0xEF);

    /* 7. Tenn multitaskeren og tidsuret globalt */
    extern volatile bool scheduler_ready;
    scheduler_ready = true;

    extern void init_pit(uint32_t frekvens);
    init_pit(100);

    asm volatile("sti");

    /* 8. Gå inn i den atomiske hovedløkken */
    kernel_main_loop();
}

void kernel_main_loop(void) {
    extern volatile bool window_manager_needs_update;
    extern volatile bool window_manager_mouse_moved;
    extern void window_manager_render_system(void);
    extern void window_manager_update_cursor(int32_t new_x, int32_t new_y);

    extern int32_t mouse_driver_get_x(void);
    extern int32_t mouse_driver_get_y(void);

    while (1) {
        process_handle_pending_launch();
        /* Sjekk 1: Ommaling av vinduer og paneler */
        if (window_manager_needs_update) {
            /* CRITICAL SECTION: Steng avbrudd så PIT-en ikke korrumperer vindus-rendringen */
            asm volatile("cli");

            window_manager_render_system();
            window_manager_needs_update = false;
            window_manager_mouse_moved = false;

            asm volatile("sti");
        }
        /* Sjekk 2: Musa har flyttet seg asynkront via mus-avbruddet */
        else if (window_manager_mouse_moved) {
            /* CRITICAL SECTION: Lås CPU-en under markør-oppdateringen */
            asm volatile("cli");

            window_manager_mouse_moved = false;
            int32_t mx = mouse_driver_get_x();
            int32_t my = mouse_driver_get_y();

            window_manager_update_cursor(mx, my);

            asm volatile("sti");
        }

        /* Sett CPU-kjernen i dvale inntil neste PIT-tidsurtick eller maskinvare-avbrudd slår inn */
        asm volatile("hlt");
    }
}
