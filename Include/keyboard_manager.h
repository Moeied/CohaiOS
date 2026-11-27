#ifndef KEYBOARD_MANAGER_H
#define KEYBOARD_MANAGER_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// 👑 DEN NYE, RENE C-INITIALISEREREN
void keyboard_manager_init(void);

// Dine eksisterende tastaturfunksjoner (f.eks. for å hente tegn)
char keyboard_get_ascii_char(void);
void keyboard_handler_c(uint8_t scancode);

#ifdef __cplusplus
}
#endif

#endif /* KEYBOARD_MANAGER_H */

