/* =======================================================================
 * FILE: Kernel/IO/keyboard_manager.c
 * DESCRIPTION: High-level PS/2 Keyboard Translation Manager.
 * ======================================================================= */

#include <stddef.h>
#include <stdbool.h>
#include "generell_io.h"
#include "keyboard_manager.h"
#include "keyboard.h"
#include "input_manager.h"

extern volatile uint8_t siste_scancode;
extern volatile bool nytt_tastetrykk;

static bool shift_pressed = false;
static bool alt_pressed = false;
extern void window_manager_cycle_windows(void);

/* Ringbuffer for brukerlands-scancodes (unngår tapte tastetrykk) */
#define KB_QUEUE_SIZE 32
static volatile uint8_t kb_queue[KB_QUEUE_SIZE];
static volatile uint8_t kb_head = 0;
static volatile uint8_t kb_tail = 0;

static void kb_push_scancode(uint8_t sc) {
    uint8_t next = (uint8_t)((kb_head + 1U) % KB_QUEUE_SIZE);
    if (next != kb_tail) {
        kb_queue[kb_head] = sc;
        kb_head = next;
    }
}

bool keyboard_pop_user_scancode(uint8_t* out_sc) {
    if (!out_sc || kb_head == kb_tail) return false;
    *out_sc = kb_queue[kb_tail];
    kb_tail = (uint8_t)((kb_tail + 1U) % KB_QUEUE_SIZE);
    return true;
}

void keyboard_manager_init(void) {
    kb_head = 0;
    kb_tail = 0;
    while (inb(0x64) & 1) {
        inb(0x60);
    }
    outb(0x64, 0xAE);
    outb(0x64, 0x20);
    uint8_t status = inb(0x60) | 0x01;
    outb(0x64, 0x60);
    outb(0x60, status);
}

char keyboard_get_ascii_char(void) {
    if (!nytt_tastetrykk) return 0;

    nytt_tastetrykk = false;
    uint8_t code = siste_scancode;

    if (code == 0x2A || code == 0x36) { shift_pressed = true; return 0; }
    if (code == 0xAA || code == 0xB6) { shift_pressed = false; return 0; }
    if (code & 0x80) return 0;

    if (shift_pressed) {
        return scancode_ascii_shift[code];
    } else {
        return scancode_ascii_base[code];
    }
}

void keyboard_handler_c(uint8_t scancode) {
    siste_scancode = scancode;
    nytt_tastetrykk = true;

    if (scancode == 0x2A || scancode == 0x36) { shift_pressed = true; }
    if (scancode == 0xAA || scancode == 0xB6) { shift_pressed = false; }
    if (scancode == 0x38) { alt_pressed = true; }
    if (scancode == 0xB8) { alt_pressed = false; }
    if (alt_pressed && scancode == 0x0F) { window_manager_cycle_windows(); return; }

    /* Send bade nedtrykk og slipp (inkl. Shift) til brukerlandets tastaturko */
    kb_push_scancode(scancode);

    input_event_t ev;
    ev.scancode = scancode;
    ev.mouse_x = 0;
    ev.mouse_y = 0;
    ev.left_button = false;
    ev.right_button = false;

    if (scancode & 0x80) {
        ev.type = EVENT_KEY_UP;
        ev.ascii = 0;
        input_manager_dispatch_event(ev);
    } else {
        char ascii_tegn = keyboard_get_ascii_char();
        ev.type = EVENT_KEY_DOWN;
        ev.ascii = ascii_tegn;
        input_manager_dispatch_event(ev);
    }
}
