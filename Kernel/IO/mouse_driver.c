/* =======================================================================
 * FILE: Kernel/IO/mouse_driver.c
 * DESCRIPTION: High-speed PS/2 Mouse Core Peripheral Hardware Driver.
 * ======================================================================= */

#include <stddef.h>
#include <stdbool.h>
#include "generell_io.h"
#include "mouse_driver.h"
#include "display_manager.h"
#include "mouse_cursor.h"
#include "input_manager.h" /* 👑 Fullt integrert! */

extern uint32_t screen_width;
extern uint32_t screen_height;

static int32_t mouse_x          = 400;
static int32_t mouse_y          = 300;
static uint8_t mouse_cycle       = 0;
static uint8_t mouse_packet_size = 3;
static uint8_t mouse_packet[4]   = {0, 0, 0, 0};
static int32_t mouse_wheel_accum = 0;
static bool    mouse_changed     = false;

volatile bool global_mouse_left_clicked = false;

static void mouse_wait(uint8_t type) {
    uint32_t timeout = 100000;
    if (type == 0) {
        while ((inb(0x64) & 2) && timeout--) { asm volatile("nop"); }
    } else {
        while (!(inb(0x64) & 1) && timeout--) { asm volatile("nop"); }
    }
}

void mouse_driver_init(void) {
    mouse_cycle       = 0;
    mouse_x           = 400;
    mouse_y           = 300;

    uint32_t clear_cycles = 100;
    while ((inb(0x64) & 1) && clear_cycles--) {
        inb(0x60);
    }

    mouse_wait(0);
    outb(0x64, 0xA8);

    mouse_wait(0);
    outb(0x64, 0x20);
    mouse_wait(1);
    uint8_t status = inb(0x60) | 0x02;

    mouse_wait(0);
    outb(0x64, 0x60);
    mouse_wait(0);
    outb(0x60, status);

    /* Aktiver PS/2 IntelliMouse scrollhjul-sekvens (sample rate 200 -> 100 -> 80) */
    const uint8_t im_seq[6] = { 0xF3, 200, 0xF3, 100, 0xF3, 80 };
    for (uint32_t i = 0; i < 6; i++) {
        mouse_wait(0);
        outb(0x64, 0xD4);
        mouse_wait(0);
        outb(0x60, im_seq[i]);
        mouse_wait(1);
        (void)inb(0x60);
    }

    /* Les musens ID (0 = standard 3-byte, 3 eller 4 = 4-byte med scrollhjul) */
    mouse_wait(0);
    outb(0x64, 0xD4);
    mouse_wait(0);
    outb(0x60, 0xF2);
    mouse_wait(1);
    (void)inb(0x60); /* ACK 0xFA */
    mouse_wait(1);
    uint8_t mouse_id = inb(0x60);
    mouse_packet_size = (mouse_id == 3 || mouse_id == 4) ? 4 : 3;
    mouse_wheel_accum = 0;

    mouse_wait(0);
    outb(0x64, 0xD4);
    mouse_wait(0);
    outb(0x60, 0xF4);

    mouse_wait(1);
    uint8_t ack = inb(0x60);
    (void)ack;
}

void mouse_driver_handle_byte(uint8_t data) {
    if (mouse_cycle == 0) {
        if (!(data & 0x08)) {
            return;
        }
    }

    *(mouse_packet + mouse_cycle) = data;
    mouse_cycle++;

    uint8_t pkt_sz = (mouse_packet_size == 4) ? 4 : 3;
    if (mouse_cycle >= pkt_sz) {
        int32_t wheel_step = 0;
        if (pkt_sz == 4) {
            int8_t raw_z = (int8_t)((*(mouse_packet + 3)) & 0x0F);
            if ((*(mouse_packet + 3)) & 0x08) raw_z = (int8_t)(raw_z | 0xF0);
            wheel_step = (int32_t)raw_z;
            mouse_wheel_accum += wheel_step;
        }
        mouse_cycle = 0;

        if (((*(mouse_packet + 0)) & 0x40) || ((*(mouse_packet + 0)) & 0x80)) {
            return;
        }

        if ((*(mouse_packet + 0)) & 0x01) {
            global_mouse_left_clicked = true;
        } else {
            global_mouse_left_clicked = false;
        }

        int32_t rel_x = (int8_t)(*(mouse_packet + 1));
        int32_t rel_y = (int8_t)(*(mouse_packet + 2));

        mouse_x += rel_x;
        mouse_y -= rel_y;

        if (mouse_x < 0) mouse_x = 0;
        if (mouse_y < 0) mouse_y = 0;
        if ((uint32_t)mouse_x >= screen_width) mouse_x = screen_width - 1;
        if ((uint32_t)mouse_y >= screen_height) mouse_y = screen_height - 1;

        mouse_changed = true;

        /* 👑 DYTT LIVE DATA TIL DYNAMISKE ABONNENTER */
        input_event_t ev;
        ev.mouse_x     = mouse_x;
        ev.mouse_y     = mouse_y;
        ev.left_button = ((*(mouse_packet + 0)) & 0x01);
        ev.right_button = ((*(mouse_packet + 0)) & 0x02);
        ev.scancode    = 0;
        ev.ascii       = 0;

        static bool forrige_venstre_klikk = false;
        static bool forrige_hoyre_klikk   = false;

        bool klikk_endret = (ev.left_button != forrige_venstre_klikk) ||
        (ev.right_button != forrige_hoyre_klikk);

        forrige_venstre_klikk = ev.left_button;
        forrige_hoyre_klikk   = ev.right_button;

        if (klikk_endret) {
            ev.type = EVENT_MOUSE_CLICK;
            extern volatile bool window_manager_needs_update;
            window_manager_needs_update = true;
        } else {
            ev.type = EVENT_MOUSE_MOVE;
        }

        input_manager_dispatch_event(ev); /* 👑 Dispatcher hendelsen live! */
    }
}

int32_t mouse_driver_get_x(void)         { return mouse_x; }
int32_t mouse_driver_get_y(void)         { return mouse_y; }
bool    mouse_driver_is_left_pressed(void) { return global_mouse_left_clicked; }
bool    mouse_driver_has_changed(void)   { return mouse_changed; }
void    mouse_driver_reset_changed(void) { mouse_changed = false; }

void mouse_driver_get_dimensions(uint32_t* w, uint32_t* h) {
    if (w) *w = 8;
    if (h) *h = 16;
}

static CursorType g_active_cursor_type = CURSOR_NORMAL;
static uint32_t   g_custom_cursor_w    = 0U;
static uint32_t   g_custom_cursor_h    = 0U;
static uint32_t   g_custom_cursor_px[32U * 32U];

void mouse_driver_set_cursor_type(CursorType type) {
    g_active_cursor_type = type;
    g_custom_cursor_w    = 0U;
    g_custom_cursor_h    = 0U;
    extern volatile bool window_manager_needs_update;
    window_manager_needs_update = true;
}

void mouse_driver_set_custom_cursor(uint32_t w, uint32_t h, const uint32_t* argb_pixels) {
    if (!argb_pixels || w == 0U || h == 0U || w > 32U || h > 32U) {
        g_custom_cursor_w = 0U;
        g_custom_cursor_h = 0U;
        return;
    }
    g_custom_cursor_w = w;
    g_custom_cursor_h = h;
    for (uint32_t i = 0U; i < w * h; i++) {
        *(g_custom_cursor_px + i) = *(argb_pixels + i);
    }
    extern volatile bool window_manager_needs_update;
    window_manager_needs_update = true;
}

void mouse_driver_render_to_buffer(uint32_t* buffer, uint32_t pitch, int32_t mx, int32_t my) {
    if (!buffer || screen_width == 0 || screen_height == 0) return;

    if (g_custom_cursor_w > 0U && g_custom_cursor_h > 0U) {
        for (uint32_t py = 0U; py < g_custom_cursor_h; py++) {
            for (uint32_t px = 0U; px < g_custom_cursor_w; px++) {
                int32_t bx = mx + (int32_t)px;
                int32_t by = my + (int32_t)py;
                if (bx >= 0 && bx < (int32_t)screen_width && by >= 0 && by < (int32_t)screen_height) {
                    uint32_t argb = *(g_custom_cursor_px + (py * g_custom_cursor_w + px));
                    uint8_t alpha = (uint8_t)((argb >> 24) & 0xFFU);
                    if (alpha >= 128U) {
                        buffer[by * pitch + bx] = (argb & 0x00FFFFFFU);
                    }
                }
            }
        }
        return;
    }

    const uint8_t (*mat)[8] = cursor_normal;
    if (g_active_cursor_type == CURSOR_HAND) mat = cursor_hand;
    else if (g_active_cursor_type == CURSOR_TEXT) mat = cursor_text;

    for (int py = 0; py < 16; py++) {
        for (int px = 0; px < 8; px++) {
            int32_t bx = mx + px;
            int32_t by = my + py;

            if (bx >= 0 && bx < (int32_t)screen_width && by >= 0 && by < (int32_t)screen_height) {
                uint8_t pixel_type = mat[py][px];
                if (pixel_type != 0) {
                    uint32_t color_value = (pixel_type == 1) ? 0x00FFFFFF : 0x00000000;
                    buffer[by * pitch + bx] = color_value;
                }
            }
        }
    }
}

bool mouse_driver_is_right_pressed(void)  { return ((*(mouse_packet + 0)) & 0x02); }
bool mouse_driver_is_middle_pressed(void) { return ((*(mouse_packet + 0)) & 0x04); }
void MouseDriver_init(void)               { mouse_driver_init(); }

int32_t mouse_driver_consume_wheel_delta(void) {
    int32_t d = mouse_wheel_accum;
    mouse_wheel_accum = 0;
    return d;
}
