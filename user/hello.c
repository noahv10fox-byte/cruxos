#define SYS_WRITE 0
#define SYS_EXIT  1
#define SYS_OPEN  2
#define SYS_READ  3
#define SYS_CLOSE 4

#define O_RDONLY 0

static inline long do_syscall(long n, long a, long b, long c) {
    long r;
    __asm__ volatile (
        "int $0x80"
        : "=a"(r)
        : "a"(n), "D"(a), "S"(b), "d"(c)
        : "rcx", "r11", "memory"
    );
    return r;
}

void _start(void) {
    long fd = do_syscall(SYS_OPEN, (long)"/hello.txt", O_RDONLY, 0);
    if (fd < 0) {
        const char *e = "open failed\n";
        do_syscall(SYS_WRITE, 1, (long)e, 11);
        do_syscall(SYS_EXIT, 1, 0, 0);
        for (;;) __asm__ volatile ("hlt");
    }
    char buf[256];
    long n = do_syscall(SYS_READ, fd, (long)buf, 256);
    do_syscall(SYS_CLOSE, fd, 0, 0);
    if (n > 0) do_syscall(SYS_WRITE, 1, (long)buf, n);
    do_syscall(SYS_EXIT, 0, 0, 0);
    for (;;) __asm__ volatile ("hlt");
}
