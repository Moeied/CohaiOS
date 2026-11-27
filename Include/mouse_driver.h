#ifndef MOUSE_DRIVER_H
#define MOUSE_DRIVER_H

#include <stdint.h>
#include <stdbool.h>

/*
 * COOPERATIVE OS - MOUSE DRIVER HEADER (CONVERTED TO C)
 * Formål: Håndtering av PS/2-mus i ren C med bakoverkompatibel C++-bro.
 */

// 👑 HVIS filen inkluderes av C++, gi den ren C-kobling
#ifdef __cplusplus
extern "C" {
#endif

void mouse_driver_init(void);
void mouse_driver_handle_byte(uint8_t data);

bool    mouse_driver_is_left_pressed(void);
bool    mouse_driver_is_right_pressed(void);
bool    mouse_driver_is_middle_pressed(void);
int32_t mouse_driver_consume_wheel_delta(void);

int32_t mouse_driver_get_x(void);
int32_t mouse_driver_get_y(void);
bool    mouse_driver_has_changed(void);
void    mouse_driver_reset_changed(void);
// Legg til denne linjen inne i extern "C"-blokken i mouse_driver.h:
void mouse_driver_lagre_bakgrunn(int32_t target_x, int32_t target_y);
void mouse_driver_render_render_peker(void); // 👑 Vår nye rydde- og tegnefunksjon!

#ifdef __cplusplus
} // Avslutter extern "C"

// 👑 C++ BACKWARD COMPATIBILITY BRO:
// Mapper det gamle klassenavnet "MouseDriver::" direkte over til de flate C-funksjonene
namespace MouseDriver {
    inline void init(void) { mouse_driver_init(); }
    inline void handleByte(uint8_t data) { mouse_driver_handle_byte(data); }
    inline bool isLeftPressed(void) { return mouse_driver_is_left_pressed(); }
    inline bool isRightPressed(void) { return mouse_driver_is_right_pressed(); }
    inline bool isMiddlePressed(void) { return mouse_driver_is_middle_pressed(); }
    inline int32_t getX(void) { return mouse_driver_get_x(); }
    inline int32_t getY(void) { return mouse_driver_get_y(); }
    inline bool hasChanged(void) { return mouse_driver_has_changed(); }
    inline void resetChanged(void) { mouse_driver_reset_changed(); }
}
#endif

#endif /* MOUSE_DRIVER_H */

