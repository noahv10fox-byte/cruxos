#ifndef PMM_H
#define PMM_H
#include <stdint.h>
#include <stddef.h>
#include "limine.h"
void pmm_init(struct limine_memmap_response *memmap, uint64_t hhdm);
void *pmm_alloc_frame(void);
void *pmm_alloc_contiguous(uint64_t frames);
void pmm_free_frame(void *phys);
uint64_t pmm_total_frames(void);
uint64_t pmm_used_frames(void);
uint64_t pmm_free_frames(void);
uint64_t pmm_frame_size(void);
uint64_t pmm_hhdm_offset(void);
#endif
