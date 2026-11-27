/* =======================================================================
 * COHAI-OS PROCESS CONTROL SUBSYSTEM (DEL 1/2)
 * Fil: Kernel/Process/process.c
 * DESCRIPTION: Agnostisk prosessregnskap styrt etter Ring-/Sudo-privilegier.
 * ======================================================================= */
#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include "process.h"
#include "program_loader.h"
#include "memory_manager.h"

extern uint8_t* disk_read_program_pages(const char* filename, uint32_t* out_pages);
extern bool     load_and_prepare_program_pages(uint8_t* fil_raw_buffer, uint32_t buffer_pages, app_launch_context_t* ctx);
extern void vmm_frigjor_sammenhengende_sider(uint64_t start_addr, uint64_t antall_sider);
extern volatile bool window_manager_needs_update;

static uint32_t neste_ledige_slot = 2;

typedef enum { PROC_STATE_FREE = 0, PROC_STATE_RUNNING } proc_state_t;

typedef struct pcb_node {
    uint32_t         pid;
    char             navn[32];
    proc_state_t     state;
    bool             is_ring0;             /* true = Root / Sudo (Privileged), false = Vanlig bruker */
    uint32_t         thread_id;            /* Kobling til schedulerens slot */
    void*            delt_bro_kjerne_ptr;  /* IPC Minne-bro */
    struct pcb_node* next;
} pcb_node_t;

static pcb_node_t* prosess_liste_hode = NULL;
static uint32_t neste_pid = 1;

volatile const char* kjerne_pending_program_sokesti    = NULL;
volatile bool        kjerne_pending_program_privileged = false;
static char pending_program_sti_buf[8 * 16];

extern void* memory_manager_allocate(uint64_t bytes);
extern void  memory_manager_free(void* ptr);

static bool str_er_lik(const char* s1, const char* s2) {
    if (s1 == NULL || s2 == NULL) return false;
    while (*s1 && (*s1 == *s2)) { s1++; s2++; }
    return *s1 == *s2;
}

const char* process_hent_filnavn(const char* sti) {
    if (sti == NULL) return NULL;
    const char* siste_skraastreker = sti;
    while (*sti) {
        if (*sti == '/') siste_skraastreker = sti + 1;
        sti++;
    }
    return siste_skraastreker;
}

/**
 * @brief Vekker prosessregnskapet og registrerer KERNEL_CORE som PID 1 i Ring 0.
 */
void init_process_manager(void) {
    prosess_liste_hode                = NULL;
    neste_pid                         = 1;
    kjerne_pending_program_sokesti    = NULL;
    kjerne_pending_program_privileged = false;

    pcb_node_t* kcore = (pcb_node_t*)memory_manager_allocate(sizeof(pcb_node_t));
    if (kcore) {
        kcore->pid                 = neste_pid++;
        kcore->thread_id           = 0;
        kcore->state               = PROC_STATE_RUNNING;
        kcore->is_ring0            = true; /* KERNEL_CORE kjører alltid med fulle rettigheter */
        kcore->delt_bro_kjerne_ptr = NULL;

        int n = 0;
        const char* knavn = "KERNEL_CORE";
        while (knavn[n] && n < 31) {
            kcore->navn[n] = knavn[n];
            n++;
        }
        kcore->navn[n] = '\0';

        kcore->next        = prosess_liste_hode;
        prosess_liste_hode = kcore;
    }
}

/**
 * @brief Tildeler en garantert unik, sekvensiell PID og lagrer privilegienivå.
 */
uint32_t process_register_new(uint32_t thread_slot, const char* name, bool is_ring0, void* bridge_ptr) {
    if (name == NULL) return 0;

    pcb_node_t* ny_prosess = (pcb_node_t*)memory_manager_allocate(sizeof(pcb_node_t));
    if (ny_prosess == NULL) return 0;

    ny_prosess->pid                 = neste_pid++;
    ny_prosess->thread_id           = thread_slot;
    ny_prosess->state               = PROC_STATE_RUNNING;
    ny_prosess->is_ring0            = is_ring0;
    ny_prosess->delt_bro_kjerne_ptr = bridge_ptr;
    ny_prosess->next                = NULL;

    if (ny_prosess->delt_bro_kjerne_ptr != NULL) {
        uint8_t* rens = (uint8_t*)ny_prosess->delt_bro_kjerne_ptr;
        for (size_t b = 0; b < 4096; b++) rens[b] = 0;
    }

    const char* ren_fil = process_hent_filnavn(name);
    int n = 0;
    while (ren_fil[n] != '\0' && n < 31) {
        ny_prosess->navn[n] = ren_fil[n];
        n++;
    }
    ny_prosess->navn[n] = '\0';

    ny_prosess->next   = prosess_liste_hode;
    prosess_liste_hode = ny_prosess;

    return ny_prosess->pid;
}

/* =======================================================================
 * COHAI-OS PROCESS CONTROL SUBSYSTEM (DEL 2/2)
 * Fil: Kernel/Process/process.c
 * ======================================================================= */

void process_unregister_by_pid(uint32_t pid) {
    pcb_node_t* forrige = NULL;
    pcb_node_t* gjeldende = prosess_liste_hode;

    while (gjeldende != NULL) {
        if (gjeldende->pid == pid) {
            /* KERNEL_CORE (PID 1) kan aldri avregistreres eller drepes! */
            if (gjeldende->pid == 1) return;

            if (gjeldende->delt_bro_kjerne_ptr != NULL) {
                memory_manager_free(gjeldende->delt_bro_kjerne_ptr);
            }

            if (forrige != NULL) forrige->next = gjeldende->next;
            else prosess_liste_hode = gjeldende->next;

            memory_manager_free(gjeldende);
            return;
        }
        forrige = gjeldende;
        gjeldende = gjeldende->next;
    }
}

bool process_is_running(const char* name) {
    if (prosess_liste_hode == NULL || name == NULL) return false;
    const char* ren_filnavn = process_hent_filnavn(name);

    pcb_node_t* gjeldende = prosess_liste_hode;
    while (gjeldende != NULL) {
        if (gjeldende->state == PROC_STATE_RUNNING) {
            if (str_er_lik(gjeldende->navn, ren_filnavn)) return true;
        }
        gjeldende = gjeldende->next;
    }
    return false;
}

void* process_get_bridge_by_pid(uint32_t pid) {
    pcb_node_t* gjeldende = prosess_liste_hode;
    while (gjeldende != NULL) {
        if (gjeldende->pid == pid) return gjeldende->delt_bro_kjerne_ptr;
        gjeldende = gjeldende->next;
    }
    return NULL;
}

bool process_is_privileged(uint32_t pid) {
    pcb_node_t* gjeldende = prosess_liste_hode;
    while (gjeldende != NULL) {
        if (gjeldende->pid == pid) return gjeldende->is_ring0;
        gjeldende = gjeldende->next;
    }
    return false;
}

bool process_set_privileged(uint32_t pid, bool privileged) {
    if (pid <= 1) return false;
    pcb_node_t* gjeldende = prosess_liste_hode;
    while (gjeldende != NULL) {
        if (gjeldende->pid == pid) {
            gjeldende->is_ring0 = privileged;
            return true;
        }
        gjeldende = gjeldende->next;
    }
    return false;
}

bool process_request_launch(const char* sti, bool privileged) {
    if (sti == NULL || *sti == '\0') return false;
    if (kjerne_pending_program_sokesti != NULL) return false;

    int i = 0;
    while (sti[i] != '\0' && i < 126) {
        pending_program_sti_buf[i] = sti[i];
        i++;
    }
    pending_program_sti_buf[i] = '\0';

    kjerne_pending_program_privileged = privileged;
    kjerne_pending_program_sokesti    = pending_program_sti_buf;
    return true;
}

void process_handle_pending_launch(void) {
    extern volatile uint32_t kjerne_pending_kill_pid;
    extern void scheduler_kill_thread_by_pid(uint32_t target_pid);

    if (kjerne_pending_kill_pid != 0) {
        uint32_t kill_pid = kjerne_pending_kill_pid;
        kjerne_pending_kill_pid = 0;

        asm volatile("cli");
        scheduler_kill_thread_by_pid(kill_pid);
        process_unregister_by_pid(kill_pid);
        asm volatile("sti");
    }

    if (kjerne_pending_program_sokesti == NULL) return;

    const char* sti = (const char*)kjerne_pending_program_sokesti;
    bool priv       = kjerne_pending_program_privileged;
    kjerne_pending_program_sokesti    = NULL;
    kjerne_pending_program_privileged = false;

    if (process_is_running(sti)) {
        return;
    }

    uint32_t pages = 0;
    uint8_t* raw_buf = disk_read_program_pages(sti, &pages);
    if (raw_buf == NULL) return;

    const char* filnavn = process_hent_filnavn(sti);

    app_launch_context_t ctx = {0};
    ctx.full_sokesti        = sti;
    ctx.ren_filnavn         = filnavn;
    ctx.vindustittel        = filnavn;
    ctx.thread_slot         = neste_ledige_slot++;
    ctx.is_privileged       = priv;
    ctx.delt_bro_kjerne_ptr = NULL;

    load_and_prepare_program_pages(raw_buf, pages, &ctx);
    vmm_frigjor_sammenhengende_sider((uint64_t)(uintptr_t)raw_buf, (uint64_t)pages);
    window_manager_needs_update = true;
}

void* process_hent_eller_opprett_bro(uint32_t pid) {
    if (pid == 0) return NULL;

    pcb_node_t* gjeldende = prosess_liste_hode;
    while (gjeldende != NULL) {
        if (gjeldende->pid == pid) {
            if (gjeldende->delt_bro_kjerne_ptr == NULL) {
                void* ny_bro = memory_manager_allocate(4096);
                if (ny_bro != NULL) {
                    uint8_t* z = (uint8_t*)ny_bro;
                    for (uint32_t i = 0; i < 4096; i++) *(z + i) = 0;
                    gjeldende->delt_bro_kjerne_ptr = ny_bro;
                }
            }
            return gjeldende->delt_bro_kjerne_ptr;
        }
        gjeldende = gjeldende->next;
    }
    return NULL;
}
