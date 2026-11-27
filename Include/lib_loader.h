/* =======================================================================
 * FILE: Include/lib_loader.h
 * DESCRIPTION: Generisk og behovsstyrt (Lazy Loading) biblioteksregister.
 *              Ingen hardkodede stier eller biblioteksnavn i kjernen.
 * ======================================================================= */
#ifndef LIB_LOADER_H
#define LIB_LOADER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Setter basismappen for dynamiske systembiblioteker (f.eks. fra SYSTEM.CFG).
 */
void lib_loader_sett_sokesti(const char* base_sti);

/**
 * @brief Henter et dynamisk bibliotek ved navn (f.eks. "libmem" eller "libmath").
 *        Hvis biblioteket allerede er lastet i RAM, returneres eksisterende API-peker.
 *        Hvis ikke, bygges stien dynamisk, filen lastes fra disk, relokeres og initieres.
 *
 * @param bib_navn        Navn på biblioteket uten mappe og uten .ELF (f.eks. "libmem")
 * @param api_struct_size Størrelse på grensesnitt-strukturen (sizeof(libmem_interface_t))
 * @return Peker til ferdig utfylt funksjonstabell, eller NULL ved feil
 */
void* lib_loader_hent_bibliotek(const char* bib_navn, uint32_t api_struct_size);
bool lib_loader_avlast_bibliotek(const char* bib_navn);

#endif /* LIB_LOADER_H */
