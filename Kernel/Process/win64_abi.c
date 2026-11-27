/* =======================================================================
 * FILE: Kernel/Process/win64_abi.c
 * DESCRIPTION: Win64 API-bro (MS x64 ABI -> CohaiOS kjerne/prosesser).
 *              Bruker __attribute__((ms_abi)) for native MS x64-kallkonvensjon.
 * ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "memory_manager.h"
#include "scheduler.h"
#include "process.h"

extern volatile uint64_t system_ticks;

typedef struct {
    const char *dll_name;
    const char *func_name;
    void       *handler_ms_abi;
} win64_api_entry_t;

static bool w64_str_eq_ci(const char *a, const char *b) {
    if (!a || !b) return false;
    while (*a && *b) {
        char ca = *a;
        char cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return false;
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

/* --- Grunnleggende kernel32.dll-funksjoner i MS x64 ABI --- */

static void __attribute__((ms_abi)) win64_ExitProcess(uint32_t exit_code) {
    (void)exit_code;
    uint32_t pid = scheduler_get_current_pid();
    if (pid > 1U) {
        process_unregister_by_pid(pid);
    }
    if (pid > 1U) scheduler_kill_thread_by_pid(pid);
    while (1) { __asm__ volatile("hlt"); }
}

static uint64_t __attribute__((ms_abi)) win64_GetStdHandle(uint32_t std_handle) {
    if (std_handle == (uint32_t)-10) return 0ULL;
    if (std_handle == (uint32_t)-11) return 1ULL;
    if (std_handle == (uint32_t)-12) return 2ULL;
    return (uint64_t)-1;
}

static int32_t __attribute__((ms_abi)) win64_WriteFile(uint64_t handle,
                                                       const void *buffer,
                                                       uint32_t bytes_to_write,
                                                       uint32_t *bytes_written,
                                                       void *overlapped) {
    (void)handle;
    (void)buffer;
    (void)overlapped;
    if (bytes_written) *bytes_written = bytes_to_write;
    return 1;
}

static void* __attribute__((ms_abi)) win64_GetProcessHeap(void) {
    return (void*)1ULL;
}

static void* __attribute__((ms_abi)) win64_HeapAlloc(void *heap, uint32_t flags, uint64_t bytes) {
    (void)heap;
    void *ptr = memory_manager_allocate(bytes);
    if (ptr && (flags & 0x00000008U)) {
        uint8_t *p = (uint8_t *)ptr;
        for (uint64_t i = 0; i < bytes; i++) p[i] = 0;
    }
    return ptr;
}

static int32_t __attribute__((ms_abi)) win64_HeapFree(void *heap, uint32_t flags, void *mem) {
    (void)heap;
    (void)flags;
    if (mem) memory_manager_free(mem);
    return 1;
}

static uint32_t __attribute__((ms_abi)) win64_GetTickCount(void) {
    return (uint32_t)(system_ticks * 10ULL);
}

static void __attribute__((ms_abi)) win64_Sleep(uint32_t ms) {
    uint64_t wait_ticks = (uint64_t)(ms + 9U) / 10ULL;
    uint64_t start = system_ticks;
    while ((system_ticks - start) < wait_ticks) {
        __asm__ volatile("hlt");
    }
}

static const win64_api_entry_t g_win64_api_table[] = {
    { "kernel32.dll", "ExitProcess",    (void*)win64_ExitProcess },
    { "kernel32.dll", "GetStdHandle",   (void*)win64_GetStdHandle },
    { "kernel32.dll", "WriteFile",      (void*)win64_WriteFile },
    { "kernel32.dll", "GetProcessHeap", (void*)win64_GetProcessHeap },
    { "kernel32.dll", "HeapAlloc",      (void*)win64_HeapAlloc },
    { "kernel32.dll", "HeapFree",       (void*)win64_HeapFree },
    { "kernel32.dll", "GetTickCount",   (void*)win64_GetTickCount },
    { "kernel32.dll", "Sleep",          (void*)win64_Sleep },
    { NULL, NULL, NULL }
};

uint64_t win64_resolve_import(const char *dll_name, const char *func_name) {
    if (!dll_name || !func_name) return 0ULL;
    for (uint32_t i = 0; g_win64_api_table[i].dll_name != NULL; i++) {
        if (w64_str_eq_ci(dll_name, g_win64_api_table[i].dll_name) &&
            w64_str_eq_ci(func_name, g_win64_api_table[i].func_name)) {
            return (uint64_t)(uintptr_t)g_win64_api_table[i].handler_ms_abi;
        }
    }
    return 0ULL;
}
