#ifndef VM_H
#define VM_H
#include <stdint.h>

#define VM_PRESENT (1ULL << 0)
#define VM_WRITE   (1ULL << 1)
#define VM_USER    (1ULL << 2)
#define VM_UNCACHED (1ULL << 3) /* sets PCD */

uint64_t vm_init(void);            /* copy current tables, switch CR3; returns CR3 phys */
void vm_map(uint64_t va, uint64_t pa, uint64_t flags);
void vm_unmap(uint64_t va);
void vm_protect(uint64_t va, uint64_t flags);
void vm_uncache_range(uint64_t va, uint64_t size);
uint64_t vm_cr3(void);
uint64_t vm_kernel_cr3(void);
void vm_set_cr3(uint64_t cr3);
uint64_t vm_create_address_space(void);
void vm_guard_page(uint64_t va);
uint64_t vm_table_count(void);
uint64_t vm_mapped_pages(void);

/* controlled #PF test hooks */
extern volatile int pf_test_mode;
extern volatile int pf_test_recovered;
extern volatile int pf_test_skip;

#endif
