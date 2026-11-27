/* =======================================================================
 * COHAI-OS PROCESS CONTROL SUBSYSTEM - INTERFACE
 * Fil: Include/process.h
 * DESCRIPTION: Prosedyrer og strukturer for livssyklushåndtering av
 *              prosesser og tråder i CohaiOS Ring 0.
 * ======================================================================= */
#ifndef PROCESS_H
#define PROCESS_H

#include <stdint.h>
#include <stdbool.h>

/* --- Delsystemets Initialisering og Kontroll --- */
void init_process_manager(void);

/* 👑 SYNKRONISERT: Returnerer nå en feilfri uint32_t (den unike PID-en)! */
uint32_t process_register_new(uint32_t thread_slot, const char* name, bool is_ring0, void* bridge_ptr);

void process_unregister_by_pid(uint32_t pid);

/* --- Rent, Logisk og PID-Basert API --- */
bool        process_is_running(const char* name);
const char* process_hent_filnavn(const char* sti);
void*       process_get_bridge_by_pid(uint32_t pid);
bool        process_is_privileged(uint32_t pid);
void* process_hent_eller_opprett_bro(uint32_t pid);
extern volatile const char* kjerne_pending_program_sokesti;
#endif /* PROCESS_H */
