static long sys_write(long fd, const void *buf, long len) {
    long r;
    __asm__ volatile ("syscall" : "=a"(r) : "a"(1), "D"(fd), "S"(buf), "d"(len) : "rcx","r11","memory");
    return r;
}
static long sys_exit(long code) {
    long r;
    __asm__ volatile ("syscall" : "=a"(r) : "a"(60), "D"(code) : "rcx","r11","memory");
    return r;
}
void _start(void) {
    const char *msg = "LINUX_HELLO_OK\n";
    sys_write(1, msg, 15);
    sys_exit(0);
    for (;;) __asm__ volatile("hlt");
}
