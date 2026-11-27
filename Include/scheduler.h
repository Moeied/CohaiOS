/* =======================================================================
 * FILE: Include/scheduler.h
 * DESCRIPTION: 64-bit Context frames and process ID abstractions.
 * ======================================================================= */
#ifndef SCHEDULER_H
#define SCHEDULER_H

#include <stdint.h>

#define THREAD_STATE_FREE     0
#define THREAD_STATE_READY    1
#define THREAD_STATE_RUNNING  2
#define THREAD_STATE_BLOCKED  3

/* Matcher 1:1 med PUSH_ALL_REGS + dummy_error_code + iretq-ramme i isr_vectors.asm */
typedef struct {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rdi, rsi, rbp, rbx, rdx, rcx, rax;
    uint64_t error_code;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} __attribute__((packed)) thread_context_t;

typedef struct {
    uint32_t  id;
    uint64_t *stack_pointer;
    uint32_t  state;
} thread_t;

void init_scheduler(void);
void lanser_bruker_traad(uint64_t user_rip, uint64_t user_rsp, uint64_t cr3, uint32_t pid, void* kjerne_bro);

uint32_t scheduler_get_current_pid(void);
uint64_t scheduler_get_current_thread_cr3(void);
void*    scheduler_get_current_thread_bridge(void);
void     scheduler_set_current_thread_state(uint32_t state);

void scheduler_wake_thread_by_pid(uint32_t target_pid);
void scheduler_kill_thread_by_pid(uint32_t target_pid);

void     scheduler_lagre_kjerne_cr3(uint64_t cr3);
void     scheduler_tving_kjerne_kontekst(void);
uint64_t scheduler_get_kernel_cr3(void);
void     scheduler_kill_current_thread(void);

int init_scheduler_core(void);
int scheduler_opprett_kjerne_traad(uint32_t thread_id, void (*entry_point)(void));

#endif /* SCHEDULER_H */
