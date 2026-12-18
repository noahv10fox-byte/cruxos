#include "linux_syscall.h"
#include "serial.h"
#include "vga.h"
#include "vm.h"
#include "pmm.h"
#include "vfs.h"
#include "task.h"
#include "telemetry.h"
#include "gdt.h"
#include "heap.h"
#include <stdint.h>
#include <stddef.h>

extern uint64_t pit_ticks(void);
extern volatile int user_mode_active;
extern volatile int user_exit_code;
extern uint64_t kernel_rsp_saved;

uint64_t linux_kstack_top = 0;

#define L_SYS_READ     0
#define L_SYS_WRITE    1
#define L_SYS_OPEN     2
#define L_SYS_CLOSE    3
#define L_SYS_FSTAT    5
#define L_SYS_MMAP     9
#define L_SYS_MPROTECT 10
#define L_SYS_BRK      12
#define L_SYS_IOCTL    16
#define L_SYS_ARCH_PRCTL 158
#define L_SYS_GETPID   39
#define L_SYS_UNAME    63
#define L_SYS_EXIT     60
#define L_SYS_EXIT_GROUP 231
#define L_SYS_GETCWD   79
#define L_SYS_CLOCK_GETTIME 228

#include "linux_syscall_impl1.inc"
#include "linux_syscall_impl2.inc"

void linux_syscall_dispatch(struct syscall_frame *f) {
    uint64_t num = f->rax;
    switch (num) {
        case L_SYS_READ:
            f->rax = (uint64_t)lsys_read(f->rdi, f->rsi, f->rdx);
            return;
        case L_SYS_WRITE:
            f->rax = (uint64_t)lsys_write(f->rdi, f->rsi, f->rdx);
            return;
        case L_SYS_OPEN:
            f->rax = (uint64_t)lsys_open(f->rdi, f->rsi, f->rdx);
            return;
        case L_SYS_CLOSE:
            f->rax = (uint64_t)lsys_close(f->rdi);
            return;
        case L_SYS_FSTAT:
            f->rax = (uint64_t)lsys_fstat(f->rdi, f->rsi);
            return;
        case L_SYS_MMAP:
            f->rax = (uint64_t)lsys_mmap(f->rdi, f->rsi, f->rdx, f->r10, f->r8, f->r9);
            return;
        case L_SYS_MPROTECT:
            f->rax = (uint64_t)lsys_mprotect(f->rdi, f->rsi, f->rdx);
            return;
        case L_SYS_BRK:
            f->rax = (uint64_t)lsys_brk(f->rdi);
            return;
        case L_SYS_IOCTL:
            f->rax = (uint64_t)lsys_ioctl(f->rdi, f->rsi, f->rdx);
            return;
        case L_SYS_ARCH_PRCTL:
            f->rax = (uint64_t)lsys_arch_prctl(f->rdi, f->rsi);
            return;
        case L_SYS_GETPID:
            f->rax = (uint64_t)lsys_getpid();
            return;
        case L_SYS_UNAME:
            f->rax = (uint64_t)lsys_uname(f->rdi);
            return;
        case L_SYS_GETCWD:
            f->rax = (uint64_t)lsys_getcwd(f->rdi, f->rsi);
            return;
        case L_SYS_CLOCK_GETTIME:
            f->rax = (uint64_t)lsys_clock_gettime(f->rdi, f->rsi);
            return;
        case L_SYS_EXIT:
        case L_SYS_EXIT_GROUP:
            lsys_exit((int)f->rdi);
            f->rax = 0;
            return;
        default:
            serial_puts("LINUX SYSCALL: unknown\n");
            f->rax = (uint64_t)-38;
            return;
    }
}

void linux_syscall_init(void) {
    lfd_init();
    uint32_t lo, hi;
    __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0xC0000080));
    uint64_t efer = ((uint64_t)hi << 32) | lo;
    efer |= 1;
    lo = (uint32_t)(efer & 0xFFFFFFFF);
    hi = (uint32_t)(efer >> 32);
    __asm__ volatile ("wrmsr" : : "a"(lo), "d"(hi), "c"(0xC0000080));
    uint64_t star = ((uint64_t)0x10 << 48) | ((uint64_t)0x08 << 32);
    lo = (uint32_t)(star & 0xFFFFFFFF);
    hi = (uint32_t)(star >> 32);
    __asm__ volatile ("wrmsr" : : "a"(lo), "d"(hi), "c"(0xC0000081));
    extern void linux_syscall_entry(void);
    uint64_t lstar = (uint64_t)linux_syscall_entry;
    lo = (uint32_t)(lstar & 0xFFFFFFFF);
    hi = (uint32_t)(lstar >> 32);
    __asm__ volatile ("wrmsr" : : "a"(lo), "d"(hi), "c"(0xC0000082));
    uint64_t sfmask = (1ULL << 9) | (1ULL << 10);
    lo = (uint32_t)(sfmask & 0xFFFFFFFF);
    hi = (uint32_t)(sfmask >> 32);
    __asm__ volatile ("wrmsr" : : "a"(lo), "d"(hi), "c"(0xC0000084));
}
