/* =======================================================================
 * FILE: Programs/shell/shell_cmd.h
 * DESCRIPTION: Programspesifikt kommandobibliotek og eksportert
 *              tjeneste-interface (shell_service_api_t) for SHELL.ELF.
 * ======================================================================= */
#ifndef SHELL_CMD_H
#define SHELL_CMD_H

#include <stdint.h>
#include <stdbool.h>

#define SHELL_MAX_COMMANDS 32

/* Callback-signatur for en registrert shell-kommando */
typedef void (*shell_cmd_handler_fn)(const char* args);

/* Eksportert tjeneste-interface som moduler/utvidelser kan bruke uten å
 * rekompilere selve hovedprogrammet (shell.c). */
typedef struct {
    void (*print)(const char* text);
    void (*put_char)(char c);
    void (*clear)(void);
    void (*refresh)(void);
    void (*set_prompt)(const char* dir_name);
    bool (*is_root)(void);
    bool (*register_command)(const char* name, const char* help_text, shell_cmd_handler_fn handler);
} shell_service_api_t;

/* Initialiserer kommandobiblioteket og registrerer standardkommandoer */
void shell_cmd_init(const shell_service_api_t* api);

/* Behandler en linje fra brukeren (inkl. passordmodus for sudo) */
void shell_cmd_execute_line(const char* line);

/* Returnerer true mens shell venter på passord til sudo (maskerer tegn) */
bool shell_cmd_is_waiting_password(void);

/* Eksportert tilgang til tjeneste-interfacet for fremtidige moduler */
const shell_service_api_t* shell_get_service_api(void);

#endif /* SHELL_CMD_H */
