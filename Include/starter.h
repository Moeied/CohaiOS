/* =======================================================================
 * Kernel/Include/starter.h - Sentral modul-starter for CohaiOS
 * ======================================================================= */
#ifndef STARTER_H
#define STARTER_H

#include <stdint.h>
#include <stdbool.h>

#define INIT_OK      1
#define INIT_ERROR   0

typedef struct {
    const char* modul_navn;
    int (*init_funksjon)(void);
    bool kritisk;
} kjerne_modul_t;

/**
 * @brief Starter opp alle registrerte kjernemoduler i strikt og trygg rekkefølge.
 */
void starter_init(void);

#endif
