#ifndef ELF_H
#define ELF_H
#include <stdint.h>
#include <stddef.h>

int elf_load(const void *data, size_t size, uint64_t *entry_out);

#endif
