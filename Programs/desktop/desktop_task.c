/* =======================================================================
 * FILE: Programs/desktop/desktop_task.c
 * DESCRIPTION: Autonomt Skrivebords-program for CohaiOS.
 * ======================================================================= */
#include "window_manager.h"
#include "memory_manager.h"
#include "config_parser.h"
#include "draw.h"
#include "text.h"
#include "display_manager.h"
#include "audio_manager.h"
#include "generell_io.h"
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

extern uint32_t screen_width;
extern uint32_t screen_height;
extern volatile bool window_manager_needs_update;

extern uint8_t* disk_read_program_pages(const char* filename, uint32_t* out_pages);
extern void     vmm_frigjor_sammenhengende_sider(uint32_t start_addr, uint32_t antall_sider);
extern void     window_manager_render_system(void);

void desktop_task_main(void) {
    /* 0. Vis oppstartsskjerm mens konfigurasjon og bakgrunnsbilde lastes */
    const char* boot_msg = "Systemet starter opp...";
    uint32_t msg_len = 23; /* 23 tegn * 8 piksler = 184 piksler bred */
    uint32_t msg_x = (screen_width > (msg_len * 8)) ? ((screen_width - (msg_len * 8)) / 2) : 10;
    uint32_t msg_y = (screen_height > 16) ? ((screen_height - 16) / 2) : 10;

    draw_rect(0, 0, screen_width, screen_height, 0x00101820);
    print_streng(msg_x, msg_y, boot_msg, 0x00FFFFFF);
    vga_backbuffer_flush();

    uint32_t bg_color = 0x003A6EA5;
    char* wallpaper_path = NULL;
    char* startsound_path = NULL;

    /* 1. Les /Config/DESKTOP.CFG med dynamisk strengallokering */
    uint32_t cfg_pages = 0;
    uint8_t* cfg_buf = disk_read_program_pages("/Config/DESKTOP.CFG", &cfg_pages);
    if (cfg_buf != NULL) {
        uint32_t cfg_bytes = cfg_pages * 4096;
        config_get_int(cfg_buf, cfg_bytes, "bgcolor", &bg_color);
        wallpaper_path  = config_get_string_alloc(cfg_buf, cfg_bytes, "wallpaper");
        startsound_path = config_get_string_alloc(cfg_buf, cfg_bytes, "startsound");
        vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)cfg_buf, (uint64_t)cfg_pages);
    }

    /* 2. Last og dekod bakgrunnsbildet i bakgrunnen mens oppstartsteksten vises */
    decoded_image_t* bg_img = NULL;
    if (wallpaper_path != NULL) {
        bg_img = window_manager_load_image(wallpaper_path);
        memory_manager_free(wallpaper_path);
    }

    /* 3. Opprett skrivebordsvinduet først nå når bildet er ferdig dekodet */
    Window* bg_win = window_manager_create_window(0, 0, screen_width, screen_height, bg_color, "Desktop");
    if (bg_win != NULL) {
        cohai_desktop.desktop_window = bg_win;
        bg_win->bakgrunns_bilde = bg_img;
    }

    /* 4. Tegn hele det ferdige skrivebordet med bakgrunnsbildet til skjermen */
    window_manager_render_system();
    window_manager_needs_update = false;

    /* 5. Spill av oppstartslyd fra DESKTOP.CFG nå som skrivebordet er synlig */
    if (startsound_path != NULL) {
        audio_play_file(startsound_path);
        memory_manager_free(startsound_path);
    }

    __asm__ volatile("sti");
    while (1) {
        asm volatile("hlt");
    }
}
