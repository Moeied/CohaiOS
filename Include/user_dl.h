#ifndef USER_DL_H
#define USER_DL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* =======================================================================
 * FILE: Include/user_dl.h
 * DESCRIPTION: PID-isolert brukerlands dynamisk ELF64-biblioteklaster.
 *              Laster selvstendige .ELF-moduler fra /LibSys/ direkte inn
 *              i den kallende prosessens (PID) eget minnerom.
 * ======================================================================= */

void* user_dl_open(const char* filepath, void* host_ctx);
void  user_dl_close(void* handle);

#endif /* USER_DL_H */
