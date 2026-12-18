#ifndef LINUX_SYSCALL_H
#define LINUX_SYSCALL_H
#include <stdint.h>
#include <stddef.h>
#include "syscall.h"

extern uint64_t linux_kstack_top;

void linux_syscall_init(void);
void linux_syscall_dispatch(struct syscall_frame *f);
int linux_elf_load(const void *data, size_t size, uint64_t *entry_out, uint64_t *stack_top_out);

#endif
