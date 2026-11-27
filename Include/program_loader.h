/* program_loader.h */
#ifndef PROGRAM_LOADER_H
#define PROGRAM_LOADER_H

#include <stdint.h>

/**
 * Last inn, valider og klargjør en binærfil for kjøring i Ring 3.
 * Returnerer: 1 ved suksess, negative verdier ved feil.
 */
int load_and_prepare_program(const char *filename);

#endif
