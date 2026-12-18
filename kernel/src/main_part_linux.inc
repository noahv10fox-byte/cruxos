#include "linux_syscall.h"

static void cmd_linux(const char *arg) {
    while (arg && (*arg == ' ' || *arg == '\t')) arg++;
    if (!arg || !*arg) { print_err("usage: linux <path>\n"); return; }
    char path[128];
    int i = 0;
    while (arg[i] && arg[i] != ' ' && i < 127) { path[i] = arg[i]; i++; }
    path[i] = 0;

    struct vfs_node *n = vfs_resolve(path);
    if (!n) { print_err("linux: not found\n"); return; }
    if (n->type != 0) { print_err("linux: not a file\n"); return; }
    if (n->size == 0 || n->size > 2*1024*1024) { print_err("linux: bad size\n"); return; }

    char *buf = (char *)kmalloc(n->size);
    if (!buf) { print_err("linux: no memory\n"); return; }
    size_t pos = 0;
    int r = vfs_file_read(n, buf, n->size, &pos);
    if (r < 0 || (size_t)r != n->size) { kfree(buf); print_err("linux: read error\n"); return; }

    serial_puts("linux: size=");
    {
        char hx[12]; int j=0; size_t v=n->size;
        char tmp[12]; int t=0; if(v==0){tmp[t++]='0';} while(v){tmp[t++]=(char)('0'+(v%10)); v/=10;}
        while(t--) hx[j++]=tmp[t]; hx[j]=0; serial_puts(hx); serial_puts("\n");
    }

    uint64_t entry = 0;
    uint64_t user_sp = 0;
    if (linux_elf_load(buf, (size_t)r, &entry, &user_sp) != 0) {
        kfree(buf);
        print_err("linux: elf load failed\n");
        return;
    }
    kfree(buf);

    void *kstack = pmm_alloc_contiguous(4);
    if (kstack) {
        tss_set_rsp0((uint64_t)kstack + 4 * 0x1000ULL);
        linux_kstack_top = (uint64_t)kstack + 4 * 0x1000ULL;
    }

    user_mode_active = 1;
    user_exit_code = 0;
    serial_puts("linux: entering\n");
    extern void linux_enter(uint64_t, uint64_t);
    linux_enter(entry, user_sp);
    serial_puts("linux: returned\n");
    outs("linux: done\n");
}
