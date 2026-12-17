#include "gdt.h"
#include <stdint.h>
#include <stddef.h>

struct gdt_entry {
    uint16_t limit_lo;
    uint16_t base_lo;
    uint8_t  base_mid;
    uint8_t  access;
    uint8_t  gran;
    uint8_t  base_hi;
} __attribute__((packed));

struct tss_entry {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iopb_offset;
} __attribute__((packed));

struct gdt_ptr {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

/* 5 entries + TSS descriptor (2 slots) */
static uint64_t gdt[7];
static struct tss_entry tss;
static struct gdt_ptr gdtp;
static uint8_t kernel_stack[16384] __attribute__((aligned(16)));

extern void gdt_flush(uint64_t ptr);
extern void tss_flush(uint16_t sel);

static void set_entry(int idx, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran) {
    struct gdt_entry e;
    e.limit_lo = limit & 0xFFFF;
    e.base_lo = base & 0xFFFF;
    e.base_mid = (base >> 16) & 0xFF;
    e.access = access;
    e.gran = (uint8_t)(((limit >> 16) & 0x0F) | (gran & 0xF0));
    e.base_hi = (base >> 24) & 0xFF;
    uint64_t v;
    __builtin_memcpy(&v, &e, 8);
    gdt[idx] = v;
}

static void set_tss(int idx, uint64_t base, uint32_t limit) {
    uint64_t lo = 0;
    uint64_t hi = 0;
    lo |= (limit & 0xFFFFULL);
    lo |= (base & 0xFFFFFFULL) << 16;
    lo |= (0x89ULL) << 40; /* present, type=available 64-bit TSS */
    lo |= ((limit >> 16) & 0xFULL) << 48;
    lo |= ((base >> 24) & 0xFFULL) << 56;
    hi |= (base >> 32) & 0xFFFFFFFFULL;
    gdt[idx] = lo;
    gdt[idx + 1] = hi;
}

void tss_set_rsp0(uint64_t rsp0) {
    tss.rsp0 = rsp0;
}

void gdt_init(void) {
    /* zero */
    for (int i = 0; i < 7; i++) gdt[i] = 0;
    uint8_t *tb = (uint8_t *)&tss;
    for (size_t i = 0; i < sizeof(tss); i++) tb[i] = 0;
    tss.iopb_offset = sizeof(tss);
    tss.rsp0 = (uint64_t)kernel_stack + sizeof(kernel_stack);

    /* null */
    set_entry(0, 0, 0, 0, 0);
    /* kernel code 0x08 */
    set_entry(1, 0, 0xFFFFF, 0x9A, 0xA0);
    /* kernel data 0x10 */
    set_entry(2, 0, 0xFFFFF, 0x92, 0xC0);
    /* user data 0x18 (placed before user code for SYSRET layout, also fine for iretq) */
    set_entry(3, 0, 0xFFFFF, 0xF2, 0xC0);
    /* user code 0x20 */
    set_entry(4, 0, 0xFFFFF, 0xFA, 0xA0);
    /* TSS 0x28 */
    set_tss(5, (uint64_t)&tss, (uint32_t)(sizeof(tss) - 1));

    gdtp.limit = sizeof(gdt) - 1;
    gdtp.base = (uint64_t)&gdt[0];
    gdt_flush((uint64_t)&gdtp);
    tss_flush(GDT_TSS);
}
