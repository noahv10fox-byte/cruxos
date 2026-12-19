#include "vm.h"
#include "pmm.h"
#include "serial.h"
#include <stdint.h>
#include <stddef.h>

#define PAGE_SIZE 4096ULL
#define ENTRIES 512

static uint64_t hhdm = 0;
static uint64_t cr3_phys = 0;
static uint64_t kernel_cr3_phys = 0;
static uint64_t *cr3_virt = 0;
static uint64_t ntables = 0;
static uint64_t npages = 0;

volatile int pf_test_mode = 0;
volatile int pf_test_recovered = 0;
volatile int pf_test_skip = 3;

static uint64_t phys_of(void *p) { return (uint64_t)p - hhdm; }
static void *virt_of(uint64_t p) { return (void *)(hhdm + p); }

static uint64_t *alloc_table(void) {
    void *p = pmm_alloc_frame();
    if (!p) return 0;
    uint64_t *t = (uint64_t *)p;
    for (int i = 0; i < ENTRIES; i++) t[i] = 0;
    ntables++;
    return t;
}

static uint64_t *clone_table(uint64_t *src, int level) {
    uint64_t *dst = alloc_table();
    if (!dst) return 0;
    for (int i = 0; i < ENTRIES; i++) {
        uint64_t e = src[i];
        if (!(e & 1)) { dst[i] = e; continue; }
        if (level == 1) {
            dst[i] = e;
            npages++;
        } else if (level == 2) {
            if (e & (1ULL << 7)) {
                dst[i] = e;
                npages += 512;
            } else {
                uint64_t child_phys = e & 0x000FFFFFFFFFF000ULL;
                uint64_t *child_virt = (uint64_t *)virt_of(child_phys);
                uint64_t *nc = clone_table(child_virt, level - 1);
                if (!nc) { dst[i] = 0; continue; }
                uint64_t newphys = phys_of(nc);
                dst[i] = (e & ~0x000FFFFFFFFFF000ULL) | newphys;
            }
        } else if (level == 3) {
            if (e & (1ULL << 7)) {
                dst[i] = e;
                npages += 512 * 512;
            } else {
                uint64_t child_phys = e & 0x000FFFFFFFFFF000ULL;
                uint64_t *child_virt = (uint64_t *)virt_of(child_phys);
                uint64_t *nc = clone_table(child_virt, level - 1);
                if (!nc) { dst[i] = 0; continue; }
                uint64_t newphys = phys_of(nc);
                dst[i] = (e & ~0x000FFFFFFFFFF000ULL) | newphys;
            }
        } else {
            uint64_t child_phys = e & 0x000FFFFFFFFFF000ULL;
            uint64_t *child_virt = (uint64_t *)virt_of(child_phys);
            uint64_t *nc = clone_table(child_virt, level - 1);
            if (!nc) { dst[i] = 0; continue; }
            uint64_t newphys = phys_of(nc);
            dst[i] = (e & ~0x000FFFFFFFFFF000ULL) | newphys;
        }
    }
    return dst;
}

uint64_t vm_init(void) {
    hhdm = pmm_hhdm_offset();
    uint32_t lo, hi;
    __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0xC0000080));
    uint64_t efer = ((uint64_t)hi << 32) | lo;
    efer |= (1ULL << 11);
    lo = (uint32_t)(efer & 0xFFFFFFFF);
    hi = (uint32_t)(efer >> 32);
    __asm__ volatile ("wrmsr" : : "a"(lo), "d"(hi), "c"(0xC0000080));

    uint64_t cr0;
    __asm__ volatile ("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= (1ULL << 16);
    __asm__ volatile ("mov %0, %%cr0" : : "r"(cr0) : "memory");

    uint64_t cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    uint64_t *cur = (uint64_t *)virt_of(cr3);
    cr3_virt = clone_table(cur, 4);
    if (!cr3_virt) return 0;
    cr3_phys = phys_of(cr3_virt);
    kernel_cr3_phys = cr3_phys;
    __asm__ volatile ("mov %0, %%cr3" : : "r"(cr3_phys) : "memory");
    return cr3_phys;
}

static uint64_t *walk(uint64_t va, int create) {
    uint64_t idx4 = (va >> 39) & 0x1FF;
    uint64_t idx3 = (va >> 30) & 0x1FF;
    uint64_t idx2 = (va >> 21) & 0x1FF;
    uint64_t idx1 = (va >> 12) & 0x1FF;

    uint64_t cur_cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cur_cr3));
    uint64_t *pml4 = (uint64_t *)virt_of(cur_cr3 & 0x000FFFFFFFFFF000ULL);
    if (!(pml4[idx4] & 1)) {
        if (!create) return 0;
        uint64_t *t = alloc_table();
        if (!t) return 0;
        pml4[idx4] = phys_of(t) | VM_PRESENT | VM_WRITE | VM_USER;
    }
    uint64_t *pdpt = (uint64_t *)virt_of(pml4[idx4] & 0x000FFFFFFFFFF000ULL);
    if (!(pdpt[idx3] & 1)) {
        if (!create) return 0;
        uint64_t *t = alloc_table();
        if (!t) return 0;
        pdpt[idx3] = phys_of(t) | VM_PRESENT | VM_WRITE | VM_USER;
    }
    if (pdpt[idx3] & (1ULL << 7)) return 0;
    uint64_t *pd = (uint64_t *)virt_of(pdpt[idx3] & 0x000FFFFFFFFFF000ULL);
    if (!(pd[idx2] & 1)) {
        if (!create) return 0;
        uint64_t *t = alloc_table();
        if (!t) return 0;
        pd[idx2] = phys_of(t) | VM_PRESENT | VM_WRITE | VM_USER;
    }
    if (pd[idx2] & (1ULL << 7)) return 0;
    uint64_t *pt = (uint64_t *)virt_of(pd[idx2] & 0x000FFFFFFFFFF000ULL);
    return &pt[idx1];
}

void vm_map(uint64_t va, uint64_t pa, uint64_t flags) {
    va &= ~(PAGE_SIZE - 1);
    uint64_t *pte = walk(va, 1);
    if (!pte) return;
    uint64_t e = (pa & 0x000FFFFFFFFFF000ULL) | VM_PRESENT;
    if (flags & VM_WRITE) e |= VM_WRITE;
    if (flags & VM_USER) e |= VM_USER;
    if (flags & VM_UNCACHED) e |= (1ULL << 4);
    *pte = e;
    npages++;
    __asm__ volatile ("invlpg (%0)" : : "r"(va) : "memory");
}

void vm_unmap(uint64_t va) {
    va &= ~(PAGE_SIZE - 1);
    uint64_t *pte = walk(va, 0);
    if (!pte) return;
    *pte = 0;
    __asm__ volatile ("invlpg (%0)" : : "r"(va) : "memory");
}

void vm_protect(uint64_t va, uint64_t flags) {
    va &= ~(PAGE_SIZE - 1);
    uint64_t *pte = walk(va, 0);
    if (!pte || !(*pte & 1)) return;
    uint64_t pa = *pte & 0x000FFFFFFFFFF000ULL;
    uint64_t e = pa | VM_PRESENT;
    if (flags & VM_WRITE) e |= VM_WRITE;
    if (flags & VM_USER) e |= VM_USER;
    if (flags & VM_UNCACHED) e |= (1ULL << 4);
    if (!(flags & (1ULL << 5))) e |= (1ULL << 63);
    *pte = e;
    __asm__ volatile ("invlpg (%0)" : : "r"(va) : "memory");
}

void vm_uncache_range(uint64_t va, uint64_t size) {
    if (size == 0) return;
    uint64_t end = va + size;
    for (uint64_t a = va & ~(PAGE_SIZE-1); a < end; a += PAGE_SIZE) {
        uint64_t *pte = walk(a, 0);
        if (pte && (*pte & 1)) *pte |= (1ULL << 4);
    }
}

uint64_t vm_cr3(void) { return cr3_phys; }
uint64_t vm_kernel_cr3(void) { return kernel_cr3_phys; }
void vm_set_cr3(uint64_t cr3) { __asm__ volatile ("mov %0, %%cr3" : : "r"(cr3) : "memory"); }
uint64_t vm_create_address_space(void) {
    if (!cr3_virt) return 0;
    uint64_t *clone = clone_table(cr3_virt, 4);
    if (!clone) return 0;
    return phys_of(clone);
}
void vm_guard_page(uint64_t va) { vm_unmap(va); }
uint64_t vm_table_count(void) { return ntables; }
uint64_t vm_mapped_pages(void) { return npages; }
