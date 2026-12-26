/* =======================================================================
• COHAI-OS ELASTIC KERNEL HEAP ALLOCATOR (LINKED-LIST OVER VMA)
• Fil: Kernel/Memory/heap.c
• DESCRIPTION: Elastisk lenket liste-allokator for kjerneobjekter:
• - Vokser dynamisk ved behov ved å hente nye virtuelle
• områder via vmm_alloker_virtuelle_sider().
• - Krymper automatisk og returnerer ubrukte VMA-segmenter
• til VMM/PMM når hele segmentet er frigjort.
• ======================================================================= */
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "memory_manager.h"
#define MIN_SPLIT_SIZE 32ULL
typedef struct heap_vma_chunk {
uint64_t pages;
struct heap_vma_chunk *next;
} heap_vma_chunk_t;
static block_header_t   *first_block = NULL;
static heap_vma_chunk_t *vma_chunks  = NULL;
void init_kernel_heap(uint64_t start_vaddr, uint64_t initial_size_bytes) {
if (start_vaddr == 0ULL || initial_size_bytes <= sizeof(block_header_t) + MIN_SPLIT_SIZE) {
return;
}
first_block          = (block_header_t *)(uintptr_t)start_vaddr;
first_block->size    = initial_size_bytes - sizeof(block_header_t);
first_block->is_free = true;
first_block->next    = NULL;
}
static bool heap_expand_via_vma(uint64_t min_payload_bytes) {
uint64_t needed_bytes = min_payload_bytes + sizeof(heap_vma_chunk_t) + sizeof(block_header_t);
uint64_t pages = (needed_bytes + PAGE_SIZE - 1ULL) / PAGE_SIZE;
if (pages < 32ULL) pages = 32ULL;
extern uint64_t pmm_alloc_contiguous_pages(uint64_t antall_sider);
    void *raw = (void *)(uintptr_t)pmm_alloc_contiguous_pages(pages);
if (raw == NULL) return false;
heap_vma_chunk_t *chunk = (heap_vma_chunk_t *)raw;
chunk->pages = pages;
chunk->next  = vma_chunks;
vma_chunks   = chunk;
block_header_t *new_blk = (block_header_t *)((uint8_t *)raw + sizeof(heap_vma_chunk_t));
new_blk->size    = (pages * PAGE_SIZE) - sizeof(heap_vma_chunk_t) - sizeof(block_header_t);
new_blk->is_free = true;
new_blk->next    = NULL;
if (first_block == NULL) {
first_block = new_blk;
return true;
}
block_header_t *tail = first_block;
while (tail->next != NULL) {
tail = tail->next;
}
tail->next = new_blk;
return true;
}
static void heap_reclaim_unused_vma_chunks(void) {
heap_vma_chunk_t *prev_c = NULL;
heap_vma_chunk_t *cur_c  = vma_chunks;
while (cur_c != NULL) {
heap_vma_chunk_t *next_c = cur_c->next;
uint64_t total_chunk_bytes = cur_c->pages * PAGE_SIZE;
uint64_t expected_payload  = total_chunk_bytes - sizeof(heap_vma_chunk_t) - sizeof(block_header_t);
block_header_t *root_blk   = (block_header_t *)((uint8_t *)cur_c + sizeof(heap_vma_chunk_t));
/* Dersom hele VMA-chunken er slått sammen til én ledig blokk, returner den til VMM/PMM! */
if (root_blk->is_free && root_blk->size == expected_payload) {
block_header_t *prev_b = NULL;
block_header_t *cur_b  = first_block;
while (cur_b != NULL) {
if (cur_b == root_blk) {
if (prev_b == NULL) first_block = cur_b->next;
else prev_b->next = cur_b->next;
break;
}
prev_b = cur_b;
cur_b  = cur_b->next;
}
if (prev_c == NULL) vma_chunks = next_c;
else prev_c->next = next_c;
extern void pmm_free_contiguous_pages(uint64_t start_phys, uint64_t antall_sider);
            pmm_free_contiguous_pages((uint64_t)(uintptr_t)cur_c, cur_c->pages);
cur_c = next_c;
continue;
}
prev_c = cur_c;
cur_c  = next_c;
}
}
void* memory_manager_allocate(uint64_t bytes) {
if (bytes == 0ULL) return NULL;
uint64_t aligned_size = (bytes + 15ULL) & ~15ULL;
for (int attempt = 0; attempt < 2; attempt++) {
block_header_t *cur = first_block;
while (cur != NULL) {
if (cur->is_free && cur->size >= aligned_size) {
if (cur->size >= aligned_size + sizeof(block_header_t) + MIN_SPLIT_SIZE) {
uint8_t *split_addr = (uint8_t *)cur + sizeof(block_header_t) + aligned_size;
block_header_t *rem = (block_header_t *)split_addr;
rem->size    = cur->size - aligned_size - sizeof(block_header_t);
rem->is_free = true;
rem->next    = cur->next;
cur->size = aligned_size;
cur->next = rem;
}
cur->is_free = false;
return (void *)((uint8_t *)cur + sizeof(block_header_t));
}
cur = cur->next;
}
if (!heap_expand_via_vma(aligned_size)) {
return NULL;
}
}
return NULL;
}
void memory_manager_free(void *ptr) {
if (ptr == NULL) return;
block_header_t *blk = (block_header_t *)((uint8_t *)ptr - sizeof(block_header_t));
blk->is_free = true;
/* Slå sammen fysisk tilstøtende ledige naboblokker */
block_header_t *cur = first_block;
while (cur != NULL && cur->next != NULL) {
uint8_t *cur_end = (uint8_t *)cur + sizeof(block_header_t) + cur->size;
if (cur->is_free && cur->next->is_free && cur_end == (uint8_t *)cur->next) {
cur->size += sizeof(block_header_t) + cur->next->size;
cur->next  = cur->next->next;
} else {
cur = cur->next;
}
}
/* Returner ubrukte VMA-segmenter tilbake til VMM/PMM */
heap_reclaim_unused_vma_chunks();
}
