#include "syscall.h"
#include "serial.h"
#include "vga.h"
#include "gdt.h"
#include <stdint.h>
#include <stddef.h>

uint64_t kernel_rsp_saved = 0;
volatile int user_mode_active = 0;
volatile int user_exit_code = 0;

extern void syscall_entry(void);
extern void user_return_point(void);
extern void idt_set_gate(int vec, void *handler, uint8_t type);

static void put_hex64(uint64_t v) {
    char buf[19]; int i=0; buf[i++]='0'; buf[i++]='x';
    for (int b=60;b>=0;b-=4){ int d=(v>>b)&0xF; buf[i++]=(d<10)?'0'+d:'a'+d-10; }
    buf[i]='\0'; serial_puts(buf);
}

static int64_t sys_write(uint64_t fd, uint64_t buf, uint64_t len) {
    (void)fd;
    const char *p = (const char *)buf;
    /* basic sanity: don't write from kernel addresses */
    if (buf >= 0xffff800000000000ULL) return -1;
    for (uint64_t i = 0; i < len; i++) {
        char c = p[i];
        serial_putc(c);
        vga_putc(c);
    }
    return (int64_t)len;
}

static void return_to_kernel(struct syscall_frame *f, int code) {
    user_exit_code = code;
    user_mode_active = 0;
    /* craft iret frame to return to kernel context */
    f->rip = (uint64_t)user_return_point;
    f->cs = GDT_KERNEL_CODE;
    f->rflags = 0x202;
    f->rsp = kernel_rsp_saved;
    f->ss = GDT_KERNEL_DATA;
    f->rax = (uint64_t)code;
}

void syscall_dispatch(struct syscall_frame *f) {
    uint64_t num = f->rax;
    switch (num) {
        case SYS_WRITE:
            f->rax = (uint64_t)sys_write(f->rdi, f->rsi, f->rdx);
            return;
        case SYS_EXIT:
            serial_puts("USER EXIT: code="); put_hex64(f->rdi); serial_puts("\n");
            return_to_kernel(f, (int)f->rdi);
            return;
        default:
            serial_puts("SYSCALL: unknown number="); put_hex64(num); serial_puts("\n");
            f->rax = (uint64_t)-1;
            return;
    }
}

void syscall_init(void) {
    /* gate is installed by idt_init via idt_set_gate; nothing else needed */
    (void)syscall_entry;
}
