[user@mypc cohai_os_64]$ cat Kernel/Memory/heap.c
/* =======================================================================
 * FILE: Kernel/Memory/heap.c
 * DESCRIPTION: 64-bit Ring 0 Heap Allocator Engine (malloc/free).
 *              Atomisk avbruddssikret (IRQ-safe) og 8-byte aligned.
 * ======================================================================= */
#include <stddef.h>
#include <stdbool.h>
#include "memory_manager.h"

static block_header_t* first_block = NULL;

extern uint8_t  *kernel_heap_start;
extern uint8_t  *kernel_heap_end;
extern uint64_t active_kernel_allocations;

static inline uint64_t heap_irq_lock(void) {
    uint64_t rflags = 0;
    asm volatile ("pushfq; popq %0; cli" : "=r"(rflags) :: "memory");
    return rflags;
}

static inline void heap_irq_unlock(uint64_t rflags) {
    asm volatile ("pushq %0; popfq" :: "r"(rflags) : "memory", "cc");
}

void* memory_manager_allocate(uint64_t bytes) {
    if (bytes == 0) return NULL;
    uint64_t aligned_size = (bytes + 7ULL) & ~7ULL;

    uint64_t flags = heap_irq_lock();

    if (first_block == NULL && (uint64_t)(kernel_heap_end - kernel_heap_start) > sizeof(block_header_t)) {
        first_block = (block_header_t*)kernel_heap_start;
        first_block->size = (uint64_t)(kernel_heap_end - kernel_heap_start) - sizeof(block_header_t);
        first_block->is_free = true;
        first_block->next = NULL;
    }

    block_header_t* current = first_block;
    block_header_t* last_block = NULL;

    while (current != NULL) {
        if (current->is_free && current->size >= aligned_size) {
            if (current->size >= aligned_size + sizeof(block_header_t) + 8ULL) {
                block_header_t* next_block = (block_header_t*)((uint8_t*)current + sizeof(block_header_t) + aligned_size);
                next_block->size = current->size - aligned_size - sizeof(block_header_t);
                next_block->is_free = true;
                next_block->next = current->next;
                current->size = aligned_size;
                current->next = next_block;
            }
            current->is_free = false;
            active_kernel_allocations++;
            heap_irq_unlock(flags);
            return (void*)((uint8_t*)current + sizeof(block_header_t));
        }
        last_block = current;
        current = current->next;
    }

    uint64_t total_paakrevd = aligned_size + sizeof(block_header_t);
    uint64_t antall_sider = (total_paakrevd + PAGE_SIZE - 1ULL) / PAGE_SIZE;
    uint64_t ekspansjon_bytes = antall_sider * PAGE_SIZE;
    uint64_t gammel_heap_end = (uint64_t)(uintptr_t)kernel_heap_end;

    if (!heap_map_nye_sider(gammel_heap_end, antall_sider)) {
        heap_irq_unlock(flags);
        return NULL;
    }

    kernel_heap_end += ekspansjon_bytes;
    block_header_t* ny_fri_blokk = (block_header_t*)(uintptr_t)gammel_heap_end;
    ny_fri_blokk->size = ekspansjon_bytes - sizeof(block_header_t);
    ny_fri_blokk->is_free = true;
    ny_fri_blokk->next = NULL;

    if (last_block != NULL) {
        last_block->next = ny_fri_blokk;
    } else {
        first_block = ny_fri_blokk;
    }

    heap_irq_unlock(flags);
    return memory_manager_allocate(bytes);
}

void memory_manager_free(void *ptr) {
    if (ptr == NULL) return;

    uint64_t flags = heap_irq_lock();

    block_header_t* header = (block_header_t*)((uint8_t*)ptr - sizeof(block_header_t));
    if (header->is_free) {
        heap_irq_unlock(flags);
        return;
    }

    header->is_free = true;
    if (active_kernel_allocations > 0) active_kernel_allocations--;

    block_header_t* current = first_block;
    while (current != NULL && current->next != NULL) {
        if (current->is_free && current->next->is_free) {
            current->size += sizeof(block_header_t) + current->next->size;
            current->next = current->next->next;
            continue;
        }
        current = current->next;
    }

    heap_irq_unlock(flags);
}
[user@mypc cohai_os_64]$ 

