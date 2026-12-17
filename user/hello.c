#define SYS_WRITE 0
#define SYS_EXIT  1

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

static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }

void _start(void) {
    const char *msg = "Hello from ring 3\n";
    do_syscall(SYS_WRITE, 1, (long)msg, slen(msg));
    do_syscall(SYS_EXIT, 0, 0, 0);
    for (;;) __asm__ volatile ("hlt");
}
