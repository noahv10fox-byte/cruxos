#include "syscall.h"
#include "serial.h"
#include "vga.h"
#include "gdt.h"
#include "vfs.h"
#include "telemetry.h"
#include "task.h"
#include <stdint.h>
#include <stddef.h>

uint64_t kernel_rsp_saved = 0;
volatile int user_mode_active = 0;
volatile int user_exit_code = 0;

extern void syscall_entry(void);
extern void user_return_point(void);
extern void idt_set_gate(int vec, void *handler, uint8_t type);

#define MAX_FD 16
#define FD_CONSOLE 0
#define FD_FILE 1

struct fd_entry {
    int used;
    int kind;
    struct vfs_node *node;
    size_t pos;
    int readable;
    int writable;
};

static struct fd_entry fdtab[MAX_FD];

static void fd_init(void) {
    for (int i = 0; i < MAX_FD; i++) {
        fdtab[i].used = 0;
        fdtab[i].kind = 0;
        fdtab[i].node = 0;
        fdtab[i].pos = 0;
        fdtab[i].readable = 0;
        fdtab[i].writable = 0;
    }
    fdtab[1].used = 1; fdtab[1].kind = FD_CONSOLE; fdtab[1].writable = 1;
    fdtab[2].used = 1; fdtab[2].kind = FD_CONSOLE; fdtab[2].writable = 1;
}

static int alloc_fd(void) {
    for (int i = 3; i < MAX_FD; i++) {
        if (!fdtab[i].used) return i;
    }
    return -1;
}

static int user_ptr_ok(uint64_t ptr, uint64_t len) {
    if (ptr >= 0xffff800000000000ULL) return 0;
    if (len > 0 && ptr + len < ptr) return 0;
    if (ptr + len > 0x0000800000000000ULL) return 0;
    return 1;
}

static void put_hex64(uint64_t v) {
    char buf[19]; int i = 0; buf[i++] = '0'; buf[i++] = 'x';
    for (int b = 60; b >= 0; b -= 4) { int d = (v >> b) & 0xF; buf[i++] = (d < 10) ? '0' + d : 'a' + d - 10; }
    buf[i] = '\0'; serial_puts(buf);
}

static void kstrncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = '\0';
}

static int64_t sys_write(uint64_t fd, uint64_t buf, uint64_t len) {
    if (!user_ptr_ok(buf, len)) return -1;
    if (fd == 1 || fd == 2) {
        const char *p = (const char *)buf;
        for (uint64_t i = 0; i < len; i++) {
            char c = p[i];
            serial_putc(c);
            vga_putc(c);
        }
        return (int64_t)len;
    }
    if (fd >= MAX_FD || !fdtab[fd].used) return -1;
    if (fdtab[fd].kind != FD_FILE) return -1;
    if (!fdtab[fd].writable) return -1;
    size_t pos = fdtab[fd].pos;
    int r = vfs_file_write(fdtab[fd].node, (const void *)buf, (size_t)len, &pos);
    if (r < 0) return -1;
    fdtab[fd].pos = pos;
    {
        uint32_t pid = task_current() ? (uint32_t)task_current()->id : 0;
        telemetry_emit(EVT_FILE_WRITE, 2, pid, (int64_t)fd, (int64_t)r, 0, "");
    }
    return (int64_t)r;
}

static int64_t sys_read(uint64_t fd, uint64_t buf, uint64_t len) {
    if (!user_ptr_ok(buf, len)) return -1;
    if (fd >= MAX_FD || !fdtab[fd].used) return -1;
    if (fdtab[fd].kind != FD_FILE) return -1;
    if (!fdtab[fd].readable) return -1;
    size_t pos = fdtab[fd].pos;
    int r = vfs_file_read(fdtab[fd].node, (void *)buf, (size_t)len, &pos);
    if (r < 0) return -1;
    fdtab[fd].pos = pos;
    {
        uint32_t pid = task_current() ? (uint32_t)task_current()->id : 0;
        telemetry_emit(EVT_FILE_READ, 2, pid, (int64_t)fd, (int64_t)r, 0, "");
    }
    return (int64_t)r;
}

static int64_t sys_open(uint64_t path_ptr, uint64_t flags) {
    if (path_ptr >= 0xffff800000000000ULL) return -1;
    char kpath[256];
    kstrncpy(kpath, (const char *)path_ptr, sizeof(kpath));
    int create = (flags & 1) ? 1 : 0;
    int readable = (flags == 0 || flags == 2) ? 1 : 0;
    int writable = (flags == 1 || flags == 2) ? 1 : 0;

    struct vfs_node *n = vfs_resolve(kpath);
    if (!n) {
        if (!create) return -1;
        if (vfs_create(kpath) != 0) return -1;
        n = vfs_resolve(kpath);
        if (!n) return -1;
    }
    if (n->type != 0) return -1;

    if (writable && flags == 1) {
        n->size = 0;
    }

    int fd = alloc_fd();
    if (fd < 0) return -1;
    fdtab[fd].used = 1;
    fdtab[fd].kind = FD_FILE;
    fdtab[fd].node = n;
    fdtab[fd].pos = 0;
    fdtab[fd].readable = readable;
    fdtab[fd].writable = writable;
    {
        uint32_t pid = task_current() ? (uint32_t)task_current()->id : 0;
        telemetry_emit(EVT_FILE_OPEN, 2, pid, (int64_t)fd, (int64_t)flags, 0, kpath);
    }
    return (int64_t)fd;
}

static int64_t sys_close(uint64_t fd) {
    if (fd < 3 || fd >= MAX_FD) return -1;
    if (!fdtab[fd].used) return -1;
    fdtab[fd].used = 0;
    fdtab[fd].node = 0;
    return 0;
}

static void return_to_kernel(struct syscall_frame *f, int code) {
    user_exit_code = code;
    user_mode_active = 0;
    f->rip = (uint64_t)user_return_point;
    f->cs = GDT_KERNEL_CODE;
    f->rflags = 0x202;
    f->rsp = kernel_rsp_saved;
    f->ss = GDT_KERNEL_DATA;
    f->rax = (uint64_t)code;
}

void syscall_dispatch(struct syscall_frame *f) {
    uint64_t num = f->rax;
    {
        uint32_t pid = task_current() ? (uint32_t)task_current()->id : 0;
        telemetry_emit(EVT_SYSCALL, 2, pid, (int64_t)num, (int64_t)f->rdi, (int64_t)f->rsi, "");
    }
    switch (num) {
        case SYS_WRITE:
            f->rax = (uint64_t)sys_write(f->rdi, f->rsi, f->rdx);
            return;
        case SYS_EXIT:
            serial_puts("USER EXIT: code="); put_hex64(f->rdi); serial_puts("\n");
            return_to_kernel(f, (int)f->rdi);
            return;
        case SYS_OPEN:
            f->rax = (uint64_t)sys_open(f->rdi, f->rsi);
            return;
        case SYS_READ:
            f->rax = (uint64_t)sys_read(f->rdi, f->rsi, f->rdx);
            return;
        case SYS_CLOSE:
            f->rax = (uint64_t)sys_close(f->rdi);
            return;
        default:
            serial_puts("SYSCALL: unknown number="); put_hex64(num); serial_puts("\n");
            f->rax = (uint64_t)-1;
            return;
    }
}

void syscall_init(void) {
    fd_init();
    (void)syscall_entry;
}
