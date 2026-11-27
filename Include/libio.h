/* Include/libio.h */
#ifndef _LIBIO_H
#define _LIBIO_H

#include <stdint.h> /* 👑 FIKS: Inkludert for at int32_t og uint8_t skal gjenkjennes feilfritt */

// Systemkall 11: Ber kjernen fylle postboksen med ferske mus-/tastaturdata
void io_update_input(void);

// Systemkall 12: Ber kjernen kjøre window_manager og flushe til skjerm
void io_refresh_screen(void);

int32_t io_get_mouse_x(void);

int32_t io_get_mouse_y(void);

int io_is_left_clicked(void);
int io_is_right_clicked(void);
int io_is_middle_clicked(void);
int32_t io_get_mouse_wheel(void);

int io_has_new_key(void);

uint8_t io_get_scancode(void);

int io_sjekk_enter_indikator(void);

#endif
