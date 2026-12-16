#include "heap.h"
#include "pmm.h"
#include "serial.h"
#include <stdint.h>
#include <stddef.h>

typedef struct block {
    size_t size;           /* payload size */
    int free;
    struct block *next;
} block_t;

static block_t *head = 0;
static uint64_t heap_total = 0;
static uint64_t heap_used = 0;

#define ALIGN8(x) (((x) + 7ULL) & ~7ULL)
#define MIN_SPLIT 16

void heap_init(void) {
    uint64_t frames = 0;
    uint8_t *base = (uint8_t *)pmm_alloc_frame();
    if (!base) return;
    frames = 1;
    uint8_t *prev = base;
    for (uint64_t i = 1; i < 256; i++) {
        uint8_t *f = (uint8_t *)pmm_alloc_frame();
        if (!f) break;
        if (f != prev + pmm_frame_size()) {
            /* not contiguous: free and stop */
            pmm_free_frame(f);
            break;
        }
        prev = f;
        frames++;
    }
    heap_total = frames * pmm_frame_size();
    head = (block_t *)base;
    head->size = heap_total - sizeof(block_t);
    head->free = 1;
    head->next = 0;
    heap_used = sizeof(block_t);
}

void *kmalloc(size_t size) {
    if (!head || size == 0) return 0;
    size = ALIGN8(size);
    block_t *cur = head;
    while (cur) {
        if (cur->free && cur->size >= size) {
            /* split if big enough */
            if (cur->size >= size + sizeof(block_t) + MIN_SPLIT) {
                block_t *n = (block_t *)((uint8_t *)cur + sizeof(block_t) + size);
                n->size = cur->size - size - sizeof(block_t);
                n->free = 1;
                n->next = cur->next;
                cur->next = n;
                cur->size = size;
            }
            cur->free = 0;
            heap_used += cur->size;
            return (void *)((uint8_t *)cur + sizeof(block_t));
        }
        cur = cur->next;
    }
    return 0;
}

static void coalesce(void) {
    block_t *cur = head;
    while (cur && cur->next) {
        if (cur->free && cur->next->free) {
            cur->size += sizeof(block_t) + cur->next->size;
            cur->next = cur->next->next;
        } else {
            cur = cur->next;
        }
    }
}

void kfree(void *ptr) {
    if (!ptr || !head) return;
    block_t *b = (block_t *)((uint8_t *)ptr - sizeof(block_t));
    /* basic sanity: pointer within heap range */
    uint8_t *base = (uint8_t *)head;
    uint8_t *end = base + heap_total;
    if ((uint8_t *)b < base || (uint8_t *)b >= end) return;
    if (b->free) return;
    b->free = 1;
    if (heap_used >= b->size) heap_used -= b->size;
    coalesce();
}

uint64_t heap_used_bytes(void) { return heap_used; }
uint64_t heap_total_bytes(void) { return heap_total; }
