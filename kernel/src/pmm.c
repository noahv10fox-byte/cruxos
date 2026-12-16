#include "pmm.h"
#include "serial.h"
#include <stdint.h>
#include <stddef.h>

#define PAGE_SIZE 4096ULL
#define MAX_MEM (1ULL << 30) /* 1 GiB */
#define BITMAP_WORDS ((MAX_MEM / PAGE_SIZE) / 64)

static uint64_t bitmap[BITMAP_WORDS];
static uint64_t total_frames = 0;
static uint64_t used_frames = 0;
static uint64_t hhdm_offset = 0;
static uint64_t mem_top = 0;

extern char __kernel_end[];

static void set_bit(uint64_t idx) { bitmap[idx / 64] |= (1ULL << (idx % 64)); }
static void clear_bit(uint64_t idx) { bitmap[idx / 64] &= ~(1ULL << (idx % 64)); }
static int test_bit(uint64_t idx) { return (int)((bitmap[idx / 64] >> (idx % 64)) & 1ULL); }

void pmm_init(struct limine_memmap_response *memmap, uint64_t hhdm) {
    hhdm_offset = hhdm;
    for (uint64_t i = 0; i < BITMAP_WORDS; i++) bitmap[i] = ~0ULL;

    if (memmap) {
        for (uint64_t i = 0; i < memmap->entry_count; i++) {
            struct limine_memmap_entry *e = memmap->entries[i];
            if (e->type != LIMINE_MEMMAP_USABLE) continue;
            uint64_t start = (e->base + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
            uint64_t end = (e->base + e->length) & ~(PAGE_SIZE - 1);
            for (uint64_t addr = start; addr < end; addr += PAGE_SIZE) {
                uint64_t idx = addr / PAGE_SIZE;
                if (idx >= BITMAP_WORDS * 64) continue;
                clear_bit(idx);
            }
            if (e->base + e->length > mem_top) mem_top = e->base + e->length;
        }
    }
    if (mem_top == 0) mem_top = MAX_MEM;
    total_frames = mem_top / PAGE_SIZE;
    if (total_frames > BITMAP_WORDS * 64) total_frames = BITMAP_WORDS * 64;

    /* Count used frames */
    used_frames = 0;
    for (uint64_t i = 0; i < total_frames; i++) if (test_bit(i)) used_frames++;
}

void *pmm_alloc_frame(void) {
    for (uint64_t i = 0; i < total_frames; i++) {
        if (!test_bit(i)) {
            set_bit(i);
            used_frames++;
            uint64_t phys = i * PAGE_SIZE;
            return (void *)(hhdm_offset + phys);
        }
    }
    return 0;
}

void pmm_free_frame(void *ptr) {
    if (!ptr) return;
    uint64_t v = (uint64_t)ptr;
    uint64_t phys = (hhdm_offset && v >= hhdm_offset) ? (v - hhdm_offset) : v;
    uint64_t idx = phys / PAGE_SIZE;
    if (idx >= total_frames) return;
    if (test_bit(idx)) {
        clear_bit(idx);
        if (used_frames > 0) used_frames--;
    }
}

uint64_t pmm_total_frames(void) { return total_frames; }
uint64_t pmm_used_frames(void) { return used_frames; }
uint64_t pmm_free_frames(void) { return (total_frames > used_frames) ? (total_frames - used_frames) : 0; }
uint64_t pmm_frame_size(void) { return PAGE_SIZE; }
uint64_t pmm_hhdm_offset(void) { return hhdm_offset; }


void *pmm_alloc_contiguous(uint64_t frames) {
    if (frames == 0) return 0;
    /* find a run of free frames */
    uint64_t run = 0, start = 0;
    for (uint64_t i = 0; i < total_frames; i++) {
        if (!test_bit(i)) {
            if (run == 0) start = i;
            run++;
            if (run >= frames) break;
        } else {
            run = 0;
        }
    }
    if (run < frames) return 0;
    /* mark used */
    for (uint64_t i = 0; i < frames; i++) {
        set_bit(start + i);
        used_frames++;
    }
    return (void *)(hhdm_offset + start * PAGE_SIZE);
}
