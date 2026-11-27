/* =======================================================================
 * FILE: Library/libcohai_core.c
 * DESCRIPTION: Central Core Runtime for all COHAI-OS Userland Binaries.
 *              Guarantees unified Service Discovery across all API modules.
 * ======================================================================= */

#include "shared_api.h"
#include <stdint.h>

/* 👑 DEN ENESTE EKTE GLOBALE PEKEREN I SYSTEMET */
volatile shared_bridge_t *boot_api_bridge = 0;

/**
 * @brief Helautomatisk Service Discovery via Syscall 0.
 *        Tilgjengelig for alle undermoduler (gfx, io, win, widget).
 */
void sjekk_og_initialiser_bro(void) {
    if (boot_api_bridge != 0) return; /* Allerede satt opp! */

        uint64_t virtuell_adresse_fra_kernel;

    /* Utfør systemkall 0 (EAX=0) for å hente den gyldige minnebroen */
    asm volatile (
        "int $0x80"
        : "=a"(virtuell_adresse_fra_kernel)
        : "a"(0)
        : "memory"
    );

    boot_api_bridge = (volatile shared_bridge_t *)virtuell_adresse_fra_kernel;
}
