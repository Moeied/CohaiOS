#include "window_manager.h"
#include "component.h"
#include <stddef.h>

extern ProgramLink* vindus_liste_hode;
extern Window* aktivt_vindu;

uint32_t window_manager_get_focused_pid(void) {
    if (aktivt_vindu == NULL) return 0;
    ProgramLink* curr = vindus_liste_hode;
    while (curr != NULL) {
        if (curr->win == aktivt_vindu) {
            return curr->pid;
        }
        curr = curr->next;
    }
    return 0;
}

void window_manager_route_key(char ascii) {
    if (component_filedialog_handle_key(ascii)) {
        return;
    }
}
