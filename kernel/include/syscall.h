#ifndef SYSCALL_H
#define SYSCALL_H
#include <stdint.h>

#define SYS_WRITE 0
#define SYS_EXIT  1
#define SYS_OPEN  2
#define SYS_READ  3
#define SYS_CLOSE 4

struct syscall_frame {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t rip, cs, rflags, rsp, ss;
};

void syscall_init(void);
void syscall_dispatch(struct syscall_frame *f);
void user_enter(uint64_t entry, uint64_t user_stack_top);

extern uint64_t kernel_rsp_saved;
extern volatile int user_mode_active;
extern volatile int user_exit_code;
extern void user_return_point(void);

#endif
