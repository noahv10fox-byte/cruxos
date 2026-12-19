/* Linux syscall implementations part 2 - included by linux_syscall.c */

static int64_t lsys_mmap(uint64_t addr, uint64_t len, uint64_t prot, uint64_t flags, uint64_t fd, uint64_t off) {
    (void)fd; (void)off;
    if (len == 0) return -22;
    len = (len + 0xFFFULL) & ~0xFFFULL;
    uint64_t base;
    if (addr && (flags & 0x10)) {
        base = addr;
    } else {
        static uint64_t mmap_next = 0x10000000ULL;
        base = mmap_next;
        mmap_next += len;
    }
    uint64_t vmflags = VM_PRESENT | VM_USER;
    if (prot & 0x2) vmflags |= VM_WRITE;
    for (uint64_t va = base; va < base + len; va += 0x1000ULL) {
        void *fr = pmm_alloc_frame();
        if (!fr) return -12;
        for (int i = 0; i < 4096; i++) ((unsigned char *)fr)[i] = 0;
        vm_map(va, (uint64_t)fr - pmm_hhdm_offset(), vmflags);
    }
    return (int64_t)base;
}

static int64_t lsys_mprotect(uint64_t addr, uint64_t len, uint64_t prot) {
    uint64_t vmflags = VM_PRESENT | VM_USER;
    if (prot & 0x2) vmflags |= VM_WRITE;
    for (uint64_t va = addr & ~0xFFFULL; va < addr + len; va += 0x1000ULL) {
        vm_protect(va, vmflags);
    }
    return 0;
}

static int64_t lsys_brk(uint64_t newbrk) {
    if (linux_brk_start == 0) {
        linux_brk_start = 0x1000000ULL;
        linux_brk = linux_brk_start;
        void *fr = pmm_alloc_frame();
        if (fr) {
            for (int i = 0; i < 4096; i++) ((unsigned char *)fr)[i] = 0;
            vm_map(linux_brk_start, (uint64_t)fr - pmm_hhdm_offset(), VM_PRESENT | VM_WRITE | VM_USER);
        }
    }
    if (newbrk == 0) return (int64_t)linux_brk;
    if (newbrk < linux_brk_start) return (int64_t)linux_brk;
    uint64_t old_end = (linux_brk + 0xFFFULL) & ~0xFFFULL;
    uint64_t new_end = (newbrk + 0xFFFULL) & ~0xFFFULL;
    for (uint64_t va = old_end; va < new_end; va += 0x1000ULL) {
        void *fr = pmm_alloc_frame();
        if (!fr) return (int64_t)linux_brk;
        for (int i = 0; i < 4096; i++) ((unsigned char *)fr)[i] = 0;
        vm_map(va, (uint64_t)fr - pmm_hhdm_offset(), VM_PRESENT | VM_WRITE | VM_USER);
    }
    linux_brk = newbrk;
    return (int64_t)linux_brk;
}

static int64_t lsys_arch_prctl(uint64_t code, uint64_t addr) {
    if (code == 0x1002) {
        uint32_t lo = (uint32_t)(addr & 0xFFFFFFFF);
        uint32_t hi = (uint32_t)(addr >> 32);
        __asm__ volatile ("wrmsr" : : "a"(lo), "d"(hi), "c"(0xC0000100));
        return 0;
    }
    if (code == 0x1003) {
        uint32_t lo, hi;
        __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(0xC0000100));
        uint64_t val = ((uint64_t)hi << 32) | lo;
        if (user_ptr_ok(addr, 8)) *(uint64_t *)addr = val;
        return 0;
    }
    return -22;
}

static int64_t lsys_uname(uint64_t buf) {
    if (!user_ptr_ok(buf, 390)) return -14;
    for (int i = 0; i < 390; i++) ((unsigned char *)buf)[i] = 0;
    const char *sn = "CruxOS";
    for (int i = 0; sn[i]; i++) ((char *)buf)[i] = sn[i];
    const char *nn = "cruxos";
    for (int i = 0; nn[i]; i++) ((char *)buf)[65 + i] = nn[i];
    const char *rel = "0.31.0";
    for (int i = 0; rel[i]; i++) ((char *)buf)[130 + i] = rel[i];
    const char *ver = "CruxOS Linux-compat";
    for (int i = 0; ver[i]; i++) ((char *)buf)[195 + i] = ver[i];
    const char *mc = "x86_64";
    for (int i = 0; mc[i]; i++) ((char *)buf)[260 + i] = mc[i];
    return 0;
}

static int64_t lsys_getpid(void) { return 1; }

static int64_t lsys_getcwd(uint64_t buf, uint64_t size) {
    if (!user_ptr_ok(buf, size)) return -14;
    const char *cwd = "/";
    int i = 0;
    for (; cwd[i] && i < (int)size - 1; i++) ((char *)buf)[i] = cwd[i];
    ((char *)buf)[i] = '\0';
    return (int64_t)buf;
}

static int64_t lsys_clock_gettime(uint64_t clk, uint64_t tp) {
    (void)clk;
    if (!user_ptr_ok(tp, 16)) return -14;
    uint64_t t = pit_ticks();
    uint64_t sec = t / 100;
    uint64_t nsec = (t % 100) * 10000000ULL;
    ((uint64_t *)tp)[0] = sec;
    ((uint64_t *)tp)[1] = nsec;
    return 0;
}

static void lsys_exit(int code) {
    serial_puts("LINUX EXIT\n");
    user_exit_code = code;
    user_mode_active = 0;
}
