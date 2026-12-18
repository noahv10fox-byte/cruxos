/* Linux syscall implementations part 1 - included by linux_syscall.c */

#define MAX_FD 16
struct lfd {
    int used;
    int kind;
    struct vfs_node *node;
    size_t pos;
    int readable;
    int writable;
};
static struct lfd lfdtab[MAX_FD];

static uint64_t linux_brk = 0;
static uint64_t linux_brk_start = 0;

static void lfd_init(void) {
    for (int i = 0; i < MAX_FD; i++) { lfdtab[i].used = 0; lfdtab[i].node = 0; lfdtab[i].pos = 0; }
    lfdtab[0].used = 1; lfdtab[0].kind = 0; lfdtab[0].readable = 1;
    lfdtab[1].used = 1; lfdtab[1].kind = 0; lfdtab[1].writable = 1;
    lfdtab[2].used = 1; lfdtab[2].kind = 0; lfdtab[2].writable = 1;
}

static int lalloc_fd(void) {
    for (int i = 3; i < MAX_FD; i++) if (!lfdtab[i].used) return i;
    return -1;
}

static int user_ptr_ok(uint64_t ptr, uint64_t len) {
    if (ptr >= 0xffff800000000000ULL) return 0;
    if (len > 0 && ptr + len < ptr) return 0;
    if (ptr + len > 0x0000800000000000ULL) return 0;
    return 1;
}

static void kstrncpy(char *dst, const char *src, size_t n) {
    size_t i = 0;
    for (; i < n - 1 && src[i]; i++) dst[i] = src[i];
    dst[i] = '\0';
}

static int64_t lsys_write(uint64_t fd, uint64_t buf, uint64_t len) {
    if (!user_ptr_ok(buf, len)) return -14;
    if (fd == 1 || fd == 2) {
        const char *p = (const char *)buf;
        for (uint64_t i = 0; i < len; i++) {
            char c = p[i];
            serial_putc(c);
            vga_putc(c);
        }
        return (int64_t)len;
    }
    if (fd >= MAX_FD || !lfdtab[fd].used) return -9;
    if (lfdtab[fd].kind != 1) return -9;
    if (!lfdtab[fd].writable) return -9;
    size_t pos = lfdtab[fd].pos;
    int r = vfs_file_write(lfdtab[fd].node, (const void *)buf, (size_t)len, &pos);
    if (r < 0) return -5;
    lfdtab[fd].pos = pos;
    return (int64_t)r;
}

static int64_t lsys_read(uint64_t fd, uint64_t buf, uint64_t len) {
    if (!user_ptr_ok(buf, len)) return -14;
    if (fd >= MAX_FD || !lfdtab[fd].used) return -9;
    if (lfdtab[fd].kind != 1) return -9;
    if (!lfdtab[fd].readable) return -9;
    size_t pos = lfdtab[fd].pos;
    int r = vfs_file_read(lfdtab[fd].node, (void *)buf, (size_t)len, &pos);
    if (r < 0) return -5;
    lfdtab[fd].pos = pos;
    return (int64_t)r;
}

static int64_t lsys_open(uint64_t path_ptr, uint64_t flags, uint64_t mode) {
    (void)mode;
    if (!user_ptr_ok(path_ptr, 1)) return -14;
    char kpath[256];
    kstrncpy(kpath, (const char *)path_ptr, sizeof(kpath));
    int create = (flags & 0x40) ? 1 : 0;
    int readable = !(flags & 0x01);
    int writable = (flags & 0x01) || (flags & 0x02);

    struct vfs_node *n = vfs_resolve(kpath);
    if (!n) {
        if (!create) return -2;
        if (vfs_create(kpath) != 0) return -5;
        n = vfs_resolve(kpath);
        if (!n) return -5;
    }
    if (n->type != 0) return -21;

    if (writable && (flags & 0x200)) n->size = 0;

    int fd = lalloc_fd();
    if (fd < 0) return -24;
    lfdtab[fd].used = 1;
    lfdtab[fd].kind = 1;
    lfdtab[fd].node = n;
    lfdtab[fd].pos = (flags & 0x400) ? n->size : 0;
    lfdtab[fd].readable = readable;
    lfdtab[fd].writable = writable;
    return (int64_t)fd;
}

static int64_t lsys_close(uint64_t fd) {
    if (fd >= MAX_FD || !lfdtab[fd].used) return -9;
    if (fd < 3) return 0;
    lfdtab[fd].used = 0;
    lfdtab[fd].node = 0;
    return 0;
}

static int64_t lsys_fstat(uint64_t fd, uint64_t buf) {
    if (!user_ptr_ok(buf, 144)) return -14;
    if (fd >= MAX_FD || !lfdtab[fd].used) return -9;
    for (int i = 0; i < 144; i++) ((unsigned char *)buf)[i] = 0;
    if (fd < 3) {
        ((unsigned long *)buf)[3] = 0x2180;
        ((unsigned long *)buf)[4] = 1;
    } else if (lfdtab[fd].node) {
        ((unsigned long *)buf)[8] = lfdtab[fd].node->size;
        ((unsigned long *)buf)[3] = 0x81a4;
        ((unsigned long *)buf)[4] = 1;
    }
    return 0;
}

static int64_t lsys_ioctl(uint64_t fd, uint64_t req, uint64_t arg) {
    (void)fd; (void)arg;
    if (req == 0x5401) {
        if (fd < 3) return 0;
        return -25;
    }
    return -25;
}
