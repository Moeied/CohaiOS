/* =======================================================================
 * COHAI-OS SYSTEM CALL DISPATCHER ENGINE (HOVEDFIL)
 * Fil: Kernel/Process/syscalls.c
 * DESCRIPTION: Agnostisk håndtering av INT 0x80 og felles kjerne-hjelpere.
 *              Delegerer domenespesifikke kall til syscalls_*.c-moduler.
 * ======================================================================= */
#include "scheduler.h"
#include "display_manager.h"
#include "window_manager.h"
#include "memory_manager.h"
#include "shared_api.h"
#include "draw.h"
#include "text.h"
#include "audio_manager.h"
#include "network_manager.h"
#include "disk_manager.h"
#include "user_fs.h"
#include "process.h"
#include "media_manager.h"
#include "component.h"
#include <stddef.h>
#include <stdbool.h>

extern void*         global_shared_bridge;
extern Widget*       window_manager_aktiv_widget;
extern ProgramLink*  vindus_liste_hode;
extern volatile bool window_manager_needs_update;

extern uint32_t scheduler_get_current_pid(void);
extern void     scheduler_set_current_thread_state(uint32_t state);
extern uint64_t pmm_alloc_page(void);
extern bool     keyboard_pop_user_scancode(uint8_t* out_sc);
extern uint32_t window_manager_get_focused_pid(void);
extern void* vmm_oversett_bruker_peker(uint64_t bruker_vaddr);
extern void*    process_hent_eller_opprett_bro(uint32_t pid);
extern bool     process_is_privileged(uint32_t pid);
extern bool     process_set_privileged(uint32_t pid, bool privileged);
extern bool     process_request_launch(const char* sti, bool privileged);
extern void  vmm_frigjor_sammenhengende_sider(uint64_t start_addr, uint64_t antall_sider);

/* --- FELLES HJELPEFUNKSJONER FOR ALLE SYSCALL-MODULER --- */

volatile shared_bridge_t* syscall_hent_prosess_bro(uint32_t pid) {
    void* bro = process_hent_eller_opprett_bro(pid);
    if (bro != NULL) {
        return (volatile shared_bridge_t*)bro;
    }

    if (global_shared_bridge == NULL) {
        uint64_t side = pmm_alloc_page();
        if (side != 0) {
            uint8_t* p = (uint8_t*)side;
            for (uint32_t i = 0; i < PAGE_SIZE; i++) *(p + i) = 0;
            global_shared_bridge = (void*)side;
        }
    }
    return (volatile shared_bridge_t*)global_shared_bridge;
}

static Window* syscall_finn_vindu_for_pid(uint32_t pid) {
    if (pid == 0U) return NULL;
    ProgramLink* link = vindus_liste_hode;
    while (link != NULL) {
        if (link->pid == pid && link->win != NULL) {
            return link->win;
        }
        link = link->next;
    }
    return NULL;
}

static Widget* syscall_finn_widget_med_id(uint32_t pid, uint32_t widget_id) {
    Window* win = syscall_finn_vindu_for_pid(pid);
    if (!win || !win->children_head) return NULL;

    ChildNode* c = win->children_head;
    while (c != NULL) {
        if (c->type == CHILD_TYPE_WIDGET && c->ptr != NULL) {
            Widget* w = (Widget*)c->ptr;
            if (w->id == widget_id) return w;
        }
        c = c->next;
    }
    return NULL;
}

/* --- INKLUDER DOMENE-SLAVER (KOMPILERES SAMLET TIL syscalls.o) --- */
#include "syscalls_gui.c"
#include "syscalls_io.c"
#include "syscalls_fs.c"
#include "syscalls_media.c"

/* --- HOVED-DISPATCHER FOR INT 0x80 --- */
void syscall_handler(thread_context_t *context) {
    uint64_t syscall_num = context->rax;
    uint32_t aktiv_pid   = scheduler_get_current_pid();
    bool     er_root     = process_is_privileged(aktiv_pid);

    volatile shared_bridge_t *box = syscall_hent_prosess_bro(aktiv_pid);

    if (syscall_num == 0) {
        context->rax = (uint64_t)(uintptr_t)box;
        return;
    }

    if (syscall_num == 10) {
        Window* ow = syscall_finn_vindu_for_pid(aktiv_pid);
        if (ow != NULL) {
            window_manager_lukk_vindu_ved_peker(ow);
        }
        scheduler_set_current_thread_state(0);
        return;
    }
    if (syscall_num == 16) { /* SYS_USER_MALLOC */
        if (box != NULL && context->rbx > 0 && context->rcx >= 600 && context->rcx <= 4000) {
            extern uint64_t vmm_alloker_bruker_heap_blokk(uint64_t adresserom_cr3, uint64_t bytes);
            uint64_t aktiv_cr3 = 0ULL;
            asm volatile("mov %%cr3, %0" : "=r"(aktiv_cr3));
            uint64_t mem_vaddr = vmm_alloker_bruker_heap_blokk(aktiv_cr3, context->rbx);
            if (mem_vaddr == 0ULL) {
                mem_vaddr = (uint64_t)(uintptr_t)memory_manager_allocate(context->rbx);
            }
            volatile uint64_t* slot = (volatile uint64_t*)((uint8_t*)box + context->rcx);
            *slot = mem_vaddr;
        }
        return;
    }
    if (syscall_num == 17) { /* SYS_USER_FREE */
        if (box != NULL && context->rcx >= 600 && context->rcx <= 4000) {
            volatile uint64_t* slot = (volatile uint64_t*)((uint8_t*)box + context->rcx);
            void* ptr = (void*)(uintptr_t)(*slot);
            if (ptr != NULL) {
                extern void vmm_frigjor_bruker_heap_blokk(uint64_t adresserom_cr3, uint64_t vaddr);
                extern uint64_t vmm_hent_user_base_vaddr(void);
                uint64_t ptr_vaddr = (uint64_t)(uintptr_t)ptr;
                uint64_t aktiv_cr3 = 0ULL;
                asm volatile("mov %%cr3, %0" : "=r"(aktiv_cr3));
                if (ptr_vaddr >= vmm_hent_user_base_vaddr()) {
                    vmm_frigjor_bruker_heap_blokk(aktiv_cr3, ptr_vaddr);
                } else {
                    memory_manager_free(ptr);
                }
            }
        }
        return;
    }

    if (syscall_handle_gui((uint32_t)syscall_num, aktiv_pid, box, context))   return;
    if (syscall_handle_io((uint32_t)syscall_num, aktiv_pid, box, er_root, context)) return;
    if (syscall_handle_fs((uint32_t)syscall_num, aktiv_pid, er_root, context)) return;
    if (syscall_handle_media((uint32_t)syscall_num, context)) return;

    context->rax = (uint64_t)-1;
}

