#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdnoreturn.h>

#include "limine.h"

__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request fb_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0
};

#include "vga.h"
#include "serial.h"
#include "keyboard.h"
#include "pmm.h"
#include "heap.h"
#include "idt.h"
#include "pic.h"
#include "pit.h"
#include "task.h"
#include "vm.h"
#include "gdt.h"
#include "syscall.h"
#include "elf.h"
#include "vfs.h"
#include "user_hello_blob.h"
#include "pci.h"
#include "e1000.h"
#include "net.h"
#include "telemetry.h"
#include "mouse.h"
#include "desktop.h"

static int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}
static int strncmp(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        if (a[i] != b[i]) return (unsigned char)a[i] - (unsigned char)b[i];
        if (a[i] == 0) return 0;
    }
    return 0;
}
static size_t strlen(const char *s) { size_t n=0; while (s[n]) n++; return n; }
static char *strcpy(char *d, const char *s) { char *r=d; while ((*d++=*s++)); return r; }

#define LINE 256
#define HIST 16

static char line[LINE];
static int linelen = 0;
static char history[HIST][LINE];
static int hist_count = 0;
static int hist_pos = 0;

static void outc(char c) {
    serial_putc(c);
    if (desktop_active()) desktop_term_putc(c);
    else vga_putc(c);
}
static void outs(const char *s) {
    while (*s) outc(*s++);
}

static void set_color(uint8_t fg, uint8_t bg) { vga_set_attr(fg, bg); }

static void prompt(void) {
    set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLUE);
    outs("crux> ");
    set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLUE);
}

static void print_err(const char *s) {
    set_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLUE);
    outs(s);
    set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLUE);
}

static void cmd_help(void) {
    outs("Commands:\n");
    outs("  help   - list commands\n");
    outs("  about  - CruxOS info\n");
    outs("  clear  - clear screen\n");
    outs("  echo   - print text\n");
    outs("  mem    - show PMM memory usage\n");
    outs("  ticks  - show PIT tick count\n");
    outs("  tasks  - list tasks (ps)\n");
    outs("  spawn <name> - create a demo task\n");
    outs("  vm     - show virtual memory status\n");
    outs("  vtest  - test VM map/unmap and #PF\n");
    outs("  screen - show framebuffer status\n");
    outs("  ls [path] - list directory\n");
    outs("  cat <file> - print file\n");
    outs("  write <file> <text> - write text to a file\n");
    outs("  mkdir <path> - create directory\n");
    outs("  rm <path> - remove file or empty dir\n");
    outs("  tree - show whole filesystem\n");
    outs("  user   - run user-space demo program\n");
    outs("  net    - show network status\n");
    outs("  arp    - resolve gateway and show ARP cache\n");
    outs("  ping <ip> - send ICMP echo\n");
    outs("  udp <ip> <port> <text> - send UDP datagram\n");
    outs("  events - show recent telemetry events\n");
    outs("  trace <pid> - show events for a process\n");
    outs("  log level <n> - set telemetry detail level 0..3\n");
    outs("  log save <path> - dump telemetry to ramfs file\n");
    outs("  theme [light|dark] - switch desktop theme\n");
    outs("  halt   - power off\n");
}

static void cmd_about(void) {
    outs("CruxOS v0.13.0\n");
    outs("Freestanding x86_64 kernel, Limine boot, QEMU.\n");
    outs("Phase 7: kernel telemetry and event bus.\n");
}

static void cmd_clear(void) {
    vga_clear();
    serial_puts("\033[2J\033[H");
}

static void cmd_echo(const char *arg) {
    outs(arg);
    outs("\n");
}

static void cmd_mem(void) {
    uint64_t total = pmm_total_frames() * pmm_frame_size();
    uint64_t used = pmm_used_frames() * pmm_frame_size();
    uint64_t free = pmm_free_frames() * pmm_frame_size();
    char buf[128];
    outs("PMM: total=");
    {
        char tmp[32]; int ti=0; uint64_t v=total;
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" used=");
    {
        char tmp[32]; int ti=0; uint64_t v=used;
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" free=");
    {
        char tmp[32]; int ti=0; uint64_t v=free;
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" bytes\n");
    outs("Heap: total=");
    {
        char tmp[32]; int ti=0; uint64_t v=heap_total_bytes();
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" used=");
    {
        char tmp[32]; int ti=0; uint64_t v=heap_used_bytes();
        if (v==0) tmp[ti++]='0';
        while (v>0){ tmp[ti++]='0'+(v%10); v/=10; }
        tmp[ti]='\0';
        for (int a=0,b=ti-1;a<b;a++,b--){ char t=tmp[a]; tmp[a]=tmp[b]; tmp[b]=t; }
        outs(tmp);
    }
    outs(" bytes\n");
    (void)buf;
}

static void cmd_ticks(void) {
    uint64_t t = pit_ticks();
    char tmp[32]; int ti=0;
    if (t==0) tmp[ti++]='0';
    while (t>0){ tmp[ti++]='0'+(t%10); t/=10; }
    tmp[ti]='\0';
    for (int a=0,b=ti-1;a<b;a++,b--){ char c=tmp[a]; tmp[a]=tmp[b]; tmp[b]=c; }
    outs("ticks=");
    outs(tmp);
    outs("\n");
}

static void cmd_tasks(void) {
    __asm__ volatile ("cli");
    outs("Tasks:\n");
    outs("  id  state    ticks  name\n");
    for (task_t *t = task_list_head(); t; t = t->next) {
        char tmp[32]; int ti=0;
        { uint64_t v=t->id; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char c=tmp[a];tmp[a]=tmp[b];tmp[b]=c;} }
        outs("  "); outs(tmp);
        const char *sn = task_state_name(t->state);
        int len = 0; while (sn[len]) len++;
        outs("  "); outs(sn);
        for (int i = len + 2; i < 9; i++) outs(" ");
        ti=0; { uint64_t v=t->ticks_used; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char c=tmp[a];tmp[a]=tmp[b];tmp[b]=c;} }
        outs(tmp);
        outs("  "); outs(t->name);
        outs("\n");
    }
    __asm__ volatile ("sti");
}

static void cmd_spawn(const char *arg) {
    while (*arg == ' ' || *arg == '\t') arg++;
    if (!*arg) { print_err("usage: spawn <name>\n"); return; }
    char name[32]; int i=0;
    while (arg[i] && arg[i] != ' ' && i < 31) { name[i]=arg[i]; i++; }
    name[i]='\0';
    task_spawn_demo(name);
    outs("spawned "); outs(name); outs("\n");
}

static void cmd_screen(void) {
    outs("framebuffer=ok\n");
}

static void cmd_vm(void) {
    char tmp[32];
    outs("VM: CR3=");
    uint64_t c = vm_cr3();
    outs("0x");
    for (int b = 60; b >= 0; b -= 4) { int d = (c >> b) & 0xF; outc((d < 10) ? '0' + d : 'a' + d - 10); }
    outs("\n");
    outs("tables=");
    uint64_t t = vm_table_count();
    int ti = 0; if (t == 0) tmp[ti++] = '0'; while (t > 0) { tmp[ti++] = '0' + (t % 10); t /= 10; } tmp[ti] = '\0';
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    outs(tmp); outs("\n");
    outs("mapped_pages=");
    uint64_t p = vm_mapped_pages();
    ti = 0; if (p == 0) tmp[ti++] = '0'; while (p > 0) { tmp[ti++] = '0' + (p % 10); p /= 10; } tmp[ti] = '\0';
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    outs(tmp); outs("\n");
}

static void cmd_vtest(void) {
    uint64_t va = 0x50000000000ULL;
    void *fr = pmm_alloc_frame();
    if (!fr) { print_err("vtest: no frame\n"); return; }
    uint64_t pa = (uint64_t)fr - pmm_hhdm_offset();
    vm_map(va, pa, VM_PRESENT | VM_WRITE);
    volatile uint64_t *ptr = (volatile uint64_t *)va;
    *ptr = 0x123456789abcdef0ULL;
    if (*ptr != 0x123456789abcdef0ULL) { print_err("vtest: data mismatch\n"); }
    else { outs("vtest: map/write/read OK\n"); }
    vm_unmap(va);
    pmm_free_frame(fr);

    void *fr2 = pmm_alloc_frame();
    if (!fr2) { print_err("vtest: no frame2\n"); return; }
    uint64_t pa2 = (uint64_t)fr2 - pmm_hhdm_offset();
    vm_map(va, pa2, VM_PRESENT);
    pf_test_mode = 1;
    pf_test_recovered = 0;
    pf_test_skip = 3;
    __asm__ volatile ("movb $0, (%0)" : : "a"((char *)va) : "memory", "cc");
    pf_test_mode = 0;
    if (pf_test_recovered) outs("vtest: read-only #PF handled OK\n");
    else print_err("vtest: #PF not triggered\n");
    vm_unmap(va);
    pmm_free_frame(fr2);
}

static void cmd_user(void) {
    outs("user: loading ELF...\\n");
    uint64_t entry = 0;
    if (elf_load(user_hello, user_hello_len, &entry) != 0) {
        print_err("user: elf load failed\\n");
        return;
    }
    uint64_t stack_top = 0x00007f0000000000ULL;
    uint64_t stack_base = stack_top - 4 * 0x1000ULL;
    for (uint64_t va = stack_base; va < stack_top; va += 0x1000ULL) {
        void *fr = pmm_alloc_frame();
        if (!fr) { print_err("user: no stack frame\\n"); return; }
        for (int i = 0; i < 4096; i++) ((unsigned char *)fr)[i] = 0;
        vm_map(va, (uint64_t)fr - pmm_hhdm_offset(), VM_PRESENT | VM_WRITE | VM_USER);
    }
    void *kstack = pmm_alloc_contiguous(4);
    if (kstack) tss_set_rsp0((uint64_t)kstack + 4 * 0x1000ULL);

    user_mode_active = 1;
    user_exit_code = 0;
    serial_puts("user: entering ring 3\\n");
    user_enter(entry, stack_top);
    serial_puts("user: returned to kernel\\n");
    outs("user: done\\n");
}

static void cmd_ls(const char *arg) {
    const char *path = (arg && *arg) ? arg : "/";
    struct vfs_node *n = vfs_resolve(path);
    if (!n) { print_err("ls: not found\\n"); return; }
    if (n->type != 1) { print_err("ls: not a directory\\n"); return; }
    for (struct vfs_node *c = n->child; c; c = c->next) {
        outs(c->name);
        if (c->type == 1) outs("/");
        outs("  ");
    }
    outs("\\n");
}

static void cmd_cat(const char *arg) {
    if (!arg || !*arg) { print_err("cat: missing file\\n"); return; }
    struct vfs_node *n = vfs_resolve(arg);
    if (!n) { print_err("cat: not found\\n"); return; }
    if (n->type != 0) { print_err("cat: not a file\\n"); return; }
    size_t pos = 0;
    char buf[256];
    for (;;) {
        int r = vfs_file_read(n, buf, sizeof(buf) - 1, &pos);
        if (r < 0) { print_err("cat: read error\\n"); return; }
        if (r == 0) break;
        buf[r] = '\0';
        outs(buf);
    }
}

static void cmd_write(const char *arg) {
    if (!arg || !*arg) { print_err("write: missing args\\n"); return; }
    char path[256];
    size_t i = 0;
    while (arg[i] && arg[i] != ' ' && i < 255) { path[i] = arg[i]; i++; }
    path[i] = '\0';
    const char *text = arg + i;
    while (*text == ' ') text++;
    struct vfs_node *n = vfs_ensure_file(path);
    if (!n) { print_err("write: cannot create file\\n"); return; }
    n->size = 0;
    size_t pos = 0;
    size_t tlen = strlen(text);
    char buf[512];
    size_t bl = tlen;
    if (bl > 500) bl = 500;
    for (size_t k = 0; k < bl; k++) buf[k] = text[k];
    buf[bl] = '\n';
    bl++;
    int r = vfs_file_write(n, buf, bl, &pos);
    if (r < 0) { print_err("write: failed (full?)\\n"); return; }
    outs("ok\\n");
}

static void cmd_mkdir(const char *arg) {
    if (!arg || !*arg) { print_err("mkdir: missing path\\n"); return; }
    if (vfs_mkdir(arg) != 0) { print_err("mkdir: failed\\n"); return; }
    outs("ok\\n");
}

static void cmd_rm(const char *arg) {
    if (!arg || !*arg) { print_err("rm: missing path\\n"); return; }
    if (vfs_remove(arg) != 0) { print_err("rm: failed\\n"); return; }
    outs("ok\\n");
}

static void print_tree(struct vfs_node *n, int depth) {
    for (int i = 0; i < depth; i++) outs("  ");
    outs(n->name);
    if (n->type == 1) outs("/");
    outs("\\n");
    for (struct vfs_node *c = n->child; c; c = c->next) print_tree(c, depth + 1);
}

static void cmd_tree(void) {
    print_tree(vfs_root(), 0);
}

static void print_u64(uint64_t v) {
    char tmp[32]; int ti = 0;
    if (v == 0) tmp[ti++] = '0';
    while (v > 0) { tmp[ti++] = '0' + (v % 10); v /= 10; }
    tmp[ti] = '\0';
    for (int a = 0, b = ti - 1; a < b; a++, b--) { char x = tmp[a]; tmp[a] = tmp[b]; tmp[b] = x; }
    outs(tmp);
}

static void print_mac(const uint8_t *m) {
    for (int i = 0; i < 6; i++) {
        int d = m[i] >> 4; outc((d < 10) ? '0' + d : 'a' + d - 10);
        d = m[i] & 0xF; outc((d < 10) ? '0' + d : 'a' + d - 10);
        if (i < 5) outc(':');
    }
}

static void cmd_net(void) {
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    outs("net: link up\n");
    outs("  MAC: "); print_mac(net_mac_bytes()); outs("\n");
    outs("  IP: "); outs(net_ip_str()); outs("\n");
    outs("  TX packets: "); print_u64(net_tx_packets()); outs("\n");
    outs("  RX packets: "); print_u64(net_rx_packets()); outs("\n");
}

static void cmd_arp(void) {
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    uint8_t mac[6];
    uint32_t gw = net_parse_ip("10.0.2.2");
    if (net_arp_resolve(gw, mac, 200) == 0) {
        outs("arp: 10.0.2.2 -> "); print_mac(mac); outs("\n");
    } else {
        outs("arp: resolve failed\n");
    }
}

static void cmd_ping(const char *arg) {
    if (!arg || !*arg) { print_err("usage: ping <ip>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    uint32_t ip = net_parse_ip(arg);
    int rtt = 0;
    int r = net_ping(ip, &rtt);
    if (r == 0) {
        outs("ping: reply from "); outs(arg); outs(" rtt="); print_u64((uint64_t)rtt); outs(" ticks\n");
    } else if (r == -2) {
        outs("ping: send failed\n");
    } else {
        outs("ping: timeout\n");
    }
}

static void cmd_udp(const char *arg) {
    if (!arg || !*arg) { print_err("usage: udp <ip> <port> <text>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char ipbuf[64]; int i = 0;
    const char *p = arg;
    while (*p == ' ' || *p == '\t') p++;
    while (*p && *p != ' ' && *p != '\t' && i < 63) ipbuf[i++] = *p++;
    ipbuf[i] = '\0';
    while (*p == ' ' || *p == '\t') p++;
    uint16_t port = 0;
    while (*p >= '0' && *p <= '9') { port = (uint16_t)(port * 10 + (uint16_t)(*p - '0')); p++; }
    while (*p == ' ' || *p == '\t') p++;
    const char *text = p;
    if (!*ipbuf || port == 0) { print_err("usage: udp <ip> <port> <text>\n"); return; }

    uint32_t ip = net_parse_ip(ipbuf);
    size_t tlen = strlen(text);
    int sr = net_udp_send(ip, port, 1234, text, tlen);
    if (sr < 0) { outs("udp: send failed\n"); return; }
    outs("udp: sent "); print_u64(tlen); outs(" bytes to "); outs(ipbuf); outs("\n");

    char rxbuf[512];
    int n = net_udp_recv(1234, rxbuf, sizeof(rxbuf) - 1, 100);
    if (n >= 0) {
        rxbuf[n] = '\0';
        outs("udp: reply: "); outs(rxbuf); outs("\n");
    } else {
        outs("udp: no reply\n");
    }
}

static void print_event(const struct telemetry_event *e) {
    outs("  #");
    { char tmp[32]; int ti=0; uint64_t v=e->seq; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); }
    outs(" t=");
    { char tmp[32]; int ti=0; uint64_t v=e->tick; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); }
    outs(" ");
    outs(telemetry_type_name(e->type));
    outs(" pid=");
    { char tmp[32]; int ti=0; uint64_t v=e->pid; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); }
    if (e->data[0]) { outs(" data="); outs(e->data); }
    outs("\n");
}

static void cmd_events(void) {
    uint64_t n = telemetry_count();
    outs("events: ");
    print_u64(n);
    outs(" (level="); print_u64(telemetry_level()); outs(")\n");
    uint64_t start = n > 32 ? (n - 32) : 0;
    for (uint64_t i = start; i < n; i++) {
        struct telemetry_event e;
        if (telemetry_get(i, &e) == 0) print_event(&e);
    }
}

static void cmd_trace(const char *arg) {
    while (*arg == ' ' || *arg == '\t') arg++;
    uint64_t pid = 0;
    if (!*arg) { print_err("usage: trace <pid>\n"); return; }
    while (*arg >= '0' && *arg <= '9') { pid = pid * 10 + (uint64_t)(*arg - '0'); arg++; }
    outs("trace: pid="); print_u64(pid); outs("\n");
    uint64_t n = telemetry_count();
    uint64_t shown = 0;
    for (uint64_t i = 0; i < n && shown < 64; i++) {
        struct telemetry_event e;
        if (telemetry_get(i, &e) == 0 && e.pid == pid) { print_event(&e); shown++; }
    }
    outs("  total="); print_u64(shown); outs("\n");
}

static void cmd_log(const char *arg) {
    while (*arg == ' ' || *arg == '\t') arg++;
    if (strncmp(arg, "level ", 6) == 0) {
        uint8_t lvl = (uint8_t)(arg[6] - '0');
        telemetry_set_level(lvl);
        outs("log level="); print_u64(lvl); outs("\n");
        return;
    }
    if (strncmp(arg, "save ", 5) == 0) {
        const char *path = arg + 5;
        while (*path == ' ' || *path == '\t') path++;
        if (!*path) { print_err("usage: log save <path>\n"); return; }
        struct vfs_node *f = vfs_ensure_file(path);
        if (!f) { print_err("log: cannot create file\n"); return; }
        f->size = 0;
        /* write lines */
        char linebuf[160];
        size_t pos = 0;
        uint64_t n = telemetry_count();
        for (uint64_t i = 0; i < n; i++) {
            struct telemetry_event e;
            if (telemetry_get(i, &e) != 0) continue;
            /* format: seq tick type pid data */
            int p = 0;
            const char *tp = telemetry_type_name(e.type);
            /* seq */
            char num[32]; int ni=0; uint64_t v=e.seq; if(v==0) num[ni++]='0'; while(v>0){num[ni++]='0'+(v%10);v/=10;}
            for(int a=ni-1;a>=0;a--) linebuf[p++]=num[a];
            linebuf[p++]=' ';
            /* tick */
            ni=0; v=e.tick; if(v==0) num[ni++]='0'; while(v>0){num[ni++]='0'+(v%10);v/=10;}
            for(int a=ni-1;a>=0;a--) linebuf[p++]=num[a];
            linebuf[p++]=' ';
            while(*tp && p < 150) linebuf[p++]=*tp++;
            linebuf[p++]=' ';
            ni=0; v=e.pid; if(v==0) num[ni++]='0'; while(v>0){num[ni++]='0'+(v%10);v/=10;}
            for(int a=ni-1;a>=0;a--) linebuf[p++]=num[a];
            linebuf[p++]=' ';
            const char *d=e.data; while(*d && p < 150) linebuf[p++]=*d++;
            linebuf[p++]='\n';
            vfs_file_write(f, linebuf, (size_t)p, &pos);
        }
        outs("log: saved "); print_u64(n); outs(" events to "); outs(path); outs("\n");
        return;
    }
    print_err("usage: log level <n> | log save <path>\n");
}


static void cmd_theme(const char *arg) {
    while (*arg == ' ' || *arg == '\t') arg++;
    if (strcmp(arg, "light") == 0) {
        desktop_set_theme(1);
        outs("theme: light\n");
        return;
    }
    if (strcmp(arg, "dark") == 0) {
        desktop_set_theme(0);
        outs("theme: dark\n");
        return;
    }
    print_err("usage: theme light|dark\n");
}

static void halt(void) {
    outs("Halting...\n");
    for (;;) __asm__ volatile ("cli; hlt");
}

static void history_push(const char *s) {
    if (s[0] == '\0') return;
    if (hist_count > 0 && strcmp(history[(hist_count - 1) % HIST], s) == 0) return;
    strcpy(history[hist_count % HIST], s);
    hist_count++;
}

static void process_line(void) {
    telemetry_emit(TELEMETRY_EVENT_CMD, task_current_id(), 0, 0, 0, line);
    if (strcmp(line, "help") == 0) cmd_help();
    else if (strcmp(line, "about") == 0) cmd_about();
    else if (strcmp(line, "clear") == 0) cmd_clear();
    else if (strcmp(line, "mem") == 0) cmd_mem();
    else if (strcmp(line, "ticks") == 0) cmd_ticks();
    else if (strcmp(line, "tasks") == 0 || strcmp(line, "ps") == 0) cmd_tasks();
    else if (strncmp(line, "spawn ", 6) == 0) cmd_spawn(line + 6);
    else if (strcmp(line, "spawn") == 0) cmd_spawn("");
    else if (strcmp(line, "vm") == 0) cmd_vm();
    else if (strcmp(line, "vtest") == 0) cmd_vtest();
    else if (strcmp(line, "screen") == 0) cmd_screen();
    else if (strcmp(line, "ls") == 0) cmd_ls("");
    else if (strncmp(line, "ls ", 3) == 0) cmd_ls(line + 3);
    else if (strcmp(line, "cat") == 0) cmd_cat("");
    else if (strncmp(line, "cat ", 4) == 0) cmd_cat(line + 4);
    else if (strcmp(line, "write") == 0) cmd_write("");
    else if (strncmp(line, "write ", 6) == 0) cmd_write(line + 6);
    else if (strcmp(line, "mkdir") == 0) cmd_mkdir("");
    else if (strncmp(line, "mkdir ", 6) == 0) cmd_mkdir(line + 6);
    else if (strcmp(line, "rm") == 0) cmd_rm("");
    else if (strncmp(line, "rm ", 3) == 0) cmd_rm(line + 3);
    else if (strcmp(line, "tree") == 0) cmd_tree();
    else if (strcmp(line, "user") == 0) cmd_user();
    else if (strcmp(line, "net") == 0) cmd_net();
    else if (strcmp(line, "arp") == 0) cmd_arp();
    else if (strcmp(line, "ping") == 0) cmd_ping("");
    else if (strncmp(line, "ping ", 5) == 0) cmd_ping(line + 5);
    else if (strcmp(line, "udp") == 0) cmd_udp("");
    else if (strncmp(line, "udp ", 4) == 0) cmd_udp(line + 4);
    else if (strcmp(line, "events") == 0) cmd_events();
    else if (strcmp(line, "trace") == 0) cmd_trace("");
    else if (strncmp(line, "trace ", 6) == 0) cmd_trace(line + 6);
    else if (strcmp(line, "log") == 0) cmd_log("");
    else if (strncmp(line, "log ", 4) == 0) cmd_log(line + 4);
    else if (strncmp(line, "echo ", 5) == 0) cmd_echo(line + 5);
    else if (strcmp(line, "echo") == 0) cmd_echo("");
    else if (strcmp(line, "halt") == 0) halt();
    else if (strcmp(line, "theme") == 0) cmd_theme("");
    else if (strncmp(line, "theme ", 6) == 0) cmd_theme(line + 6);
    else if (line[0] == '\0') { /* empty */ }
    else {
        print_err("Unknown command: ");
        outs(line);
        outs("\n");
    }
}

static void recall_history(int pos) {
    /* clear current line */
    while (linelen > 0) { outc('\b'); outc(' '); outc('\b'); linelen--; }
    if (pos < 0 || pos >= hist_count) return;
    const char *s = history[pos % HIST];
    linelen = 0;
    while (s[linelen] && linelen < LINE - 1) { line[linelen] = s[linelen]; outc(line[linelen]); linelen++; }
    line[linelen] = 0;
}

void kernel_main(void) {
    struct fb_info fbinfo = {0};

    serial_init();

    if (!limine_base_revision_supported()) {
        for (;;) __asm__ volatile ("hlt");
    }

    uint64_t hhdm = hhdm_request.response ? hhdm_request.response->offset : 0;
    pmm_set_hhdm_offset(hhdm);

    if (memmap_request.response) {
        pmm_init(memmap_request.response);
    }

    if (fb_request.response && fb_request.response->framebuffer_count > 0) {
        struct limine_framebuffer *lfb = fb_request.response->framebuffers[0];
        fbinfo.address = lfb->address;
        fbinfo.width = lfb->width;
        fbinfo.height = lfb->height;
        fbinfo.pitch = lfb->pitch;
        fbinfo.bpp = lfb->bpp;
    }

    heap_init();
    vm_init();
    vfs_init();
    gdt_init();
    telemetry_init();
    task_init();

    /* Interrupts */
    pic_init();
    for (int i = 1; i < 16; i++) pic_set_mask(i);
    pit_init(100);
    idt_init();
    syscall_init();
    net_init();
    if (net_present() && e1000_irq_line() >= 0) pic_clear_mask((uint8_t)e1000_irq_line());

    serial_puts("Type 'help' for commands.\n\n");
    vga_init(&fbinfo);
    if (fbinfo.address) vm_uncache_range((uint64_t)fbinfo.address, fbinfo.width * fbinfo.height * 4);

    desktop_boot_splash(1, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    keyboard_init();
    mouse_init();
    desktop_boot_splash(2, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_boot_splash(3, 6);
    pic_clear_mask(0);
    __asm__ volatile ("sti");
    pic_clear_mask(1);
    pic_clear_mask(12);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_boot_splash(4, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_init();
    desktop_boot_splash(5, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_boot_splash(6, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_set_active(1);
    /* simple fade-in: render a few frames so open_anim plays */
    for (int f=0; f<8; f++) { desktop_render(); uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 3 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    prompt();

    uint64_t last_render = 0;
    for (;;) {
        if (desktop_active()) {
            desktop_handle_mouse();
            uint64_t now = pit_ticks();
            if (now - last_render >= 3) {
                desktop_render();
                last_render = now;
            }
        } else {
            vga_tick();
        }
        if (!keyboard_has_char()) {
            yield();
            continue;
        }
        int c = keyboard_getc();
        if (desktop_active()) desktop_handle_key(c);
        if (c == KEY_ENTER) {
            process_line();
            linelen = 0;
            continue;
        }
        if (c == KEY_BACKSPACE) {
            if (linelen > 0) {
                linelen--;
                line[linelen] = 0;
                /* redraw */
                if (desktop_active()) desktop_term_putc('\b');
                else { vga_putc('\b'); vga_putc(' '); vga_putc('\b'); }
                serial_putc('\b'); serial_putc(' '); serial_putc('\b');
            }
            continue;
        }
        if (c == KEY_UP) {
            if (hist_count > 0 && hist_pos > 0) {
                hist_pos--;
                recall_history(hist_pos);
            }
            continue;
        }
        if (c == KEY_DOWN) {
            if (hist_pos < hist_count) {
                hist_pos++;
                if (hist_pos >= hist_count) {
                    while (linelen > 0) { outc('\b'); outc(' '); outc('\b'); linelen--; }
                    line[0] = 0;
                } else {
                    recall_history(hist_pos);
                }
            }
            continue;
        }
        if (c == KEY_LEFT || c == KEY_RIGHT) {
            continue;
        }
        if (c >= 32 && c < 127 && linelen < LINE - 1) {
            line[linelen++] = (char)c;
            line[linelen] = 0;
            outc((char)c);
        }
    }
}
 