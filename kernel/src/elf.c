#include "elf.h"
#include "vm.h"
#include "pmm.h"
#include "serial.h"
#include <stdint.h>
#include <stddef.h>

#define ELFCLASS64 2
#define EM_X86_64 62
#define ET_EXEC 2
#define PT_LOAD 1
#define PF_W 2

typedef struct {
    unsigned char e_ident[16];
    uint16_t e_type;
    uint16_t e_machine;
    uint32_t e_version;
    uint64_t e_entry;
    uint64_t e_phoff;
    uint64_t e_shoff;
    uint32_t e_flags;
    uint16_t e_ehsize;
    uint16_t e_phentsize;
    uint16_t e_phnum;
    uint16_t e_shentsize;
    uint16_t e_shnum;
    uint16_t e_shstrndx;
} Elf64_Ehdr;

typedef struct {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} Elf64_Phdr;

static void *memcpy_local(void *d, const void *s, size_t n) {
    uint8_t *dd = d; const uint8_t *ss = s;
    for (size_t i = 0; i < n; i++) dd[i] = ss[i];
    return d;
}
static void *memset_local(void *d, int v, size_t n) {
    uint8_t *dd = d;
    for (size_t i = 0; i < n; i++) dd[i] = (uint8_t)v;
    return d;
}

static uint64_t hhdm_off(void) { return pmm_hhdm_offset(); }

int elf_load(const void *data, size_t size, uint64_t *entry_out) {
    if (size < sizeof(Elf64_Ehdr)) return -1;
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)data;
    if (eh->e_ident[0] != 0x7f || eh->e_ident[1] != 'E' ||
        eh->e_ident[2] != 'L' || eh->e_ident[3] != 'F') return -1;
    if (eh->e_ident[4] != ELFCLASS64) return -1;
    if (eh->e_machine != EM_X86_64) return -1;
    if (eh->e_type != ET_EXEC) return -1;
    if (eh->e_phoff + (uint64_t)eh->e_phnum * sizeof(Elf64_Phdr) > size) return -1;

    for (int i = 0; i < eh->e_phnum; i++) {
        const Elf64_Phdr *ph = (const Elf64_Phdr *)((const char *)data + eh->e_phoff + i * eh->e_phentsize);
        if (ph->p_type != PT_LOAD) continue;
        if (ph->p_memsz == 0) continue;
        if (ph->p_filesz > ph->p_memsz) return -1;
        if (ph->p_offset + ph->p_filesz > size) return -1;

        uint64_t seg_vaddr = ph->p_vaddr;
        uint64_t seg_memsz = ph->p_memsz;
        uint64_t seg_filesz = ph->p_filesz;
        uint64_t seg_off = ph->p_offset;

        uint64_t vstart = seg_vaddr & ~0xFFFULL;
        uint64_t vend = (seg_vaddr + seg_memsz + 0xFFFULL) & ~0xFFFULL;
        uint64_t flags = VM_PRESENT | VM_USER;
        if (ph->p_flags & PF_W) flags |= VM_WRITE;

        for (uint64_t va = vstart; va < vend; va += 0x1000ULL) {
            void *fr = pmm_alloc_frame();
            if (!fr) return -1;
            memset_local(fr, 0, 0x1000);

            uint64_t page_end = va + 0x1000ULL;
            uint64_t copy_src_start = seg_vaddr;
            uint64_t copy_src_end = seg_vaddr + seg_filesz;
            uint64_t from = va > copy_src_start ? va : copy_src_start;
            uint64_t to = page_end < copy_src_end ? page_end : copy_src_end;
            if (to > from) {
                uint64_t dst_off = from - va;
                uint64_t src_off = from - seg_vaddr;
                memcpy_local((uint8_t *)fr + dst_off, (const uint8_t *)data + seg_off + src_off, (size_t)(to - from));
            }

            vm_map(va, (uint64_t)fr - hhdm_off(), flags);
        }
    }
    if (entry_out) *entry_out = eh->e_entry;
    return 0;
}
