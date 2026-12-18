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
#include "net_tools.h"
#include "sombra.h"
#include "recon.h"
#include "telemetry.h"
#include "mouse.h"
#include "desktop.h"
#include "crypto.h"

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
    outs("  sniff <on|off|dump|clear|save|filter> - packet capture\n");
    outs("  sniff save <path> - save capture to file\n");
    outs("  http get <ip> <port> <path> - HTTP GET\n");
    outs("  recon <ip> - ping, arp and common-port scan\n");
    outs("  arp table - show ARP cache\n");
    outs("  sombra status - Sombra summary\n");
    outs("  scan arp [baseip] - ARP host scan\n");
    outs("  scan ports <ip> [start-end] - TCP SYN scan\n");
    outs("  tcp <ip> <port> <text> - TCP connect and send\n");
    outs("  spoof arp <target> <spoofed> <count> - ARP poison (shadow)\n");
    outs("  synflood <ip> <port> <count> - SYN flood (shadow)\n");
    outs("  sha256 <text> - SHA-256 hash\n");
    outs("  crc32 <text> - CRC32 hash\n");
    outs("  crypt <enc|dec> <path> <key> - RC4 file encrypt/decrypt\n");
    outs("  shadow <on|off> - toggle shadow mode\n");
    outs("  halt   - power off\n");
}

static void cmd_about(void) {
    outs("CruxOS v0.18.0\n");
    outs("Freestanding x86_64 kernel, Limine boot, QEMU.\n");
    outs("Phase 14: Files app, recon, visual polish, deeper network tests.\n");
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
    uint64_t va = 0x500000000000ULL;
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

static void cmd_http(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: http get <ip> <port> <path>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    /* parse: get <ip> <port> <path> */
    if (strncmp(arg, "get", 3) == 0) {
        const char *p = arg + 3; while (*p==' '||*p=='\t') p++;
        char ipbuf[64]; int i=0;
        while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
        while (*p==' '||*p=='\t') p++;
        uint16_t port=0; while (*p>='0' && *p<='9') { port=(uint16_t)(port*10+(*p-'0')); p++; }
        while (*p==' '||*p=='\t') p++;
        const char *path = (*p) ? p : "/";
        if (!*ipbuf || port==0) { print_err("usage: http get <ip> <port> <path>\n"); return; }
        uint32_t ip = net_parse_ip(ipbuf);
        char resp[256];
        int rtt=0;
        int r = http_get(ip, port, path, resp, sizeof(resp), &rtt);
        if (r == 0) {
            outs("http: "); outs(resp); outs(" (rtt="); 
            /* print rtt */
            char tmp[16]; int ti=0; uint64_t v=(uint64_t)rtt; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); outs(" ticks)\n");
        } else if (r == -2) {
            outs("http: timeout (no response)\n");
        } else {
            outs("http: connect failed\n");
        }
    } else {
        print_err("usage: http get <ip> <port> <path>\n");
    }
}

static void cmd_arp_table(void) {
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    void cb(const char *t){ outs(t); outs("\n"); }
    arp_table_print(cb);
}

static void cmd_sombra_status(void) {
    void cb(const char *t){ outs(t); outs("\n"); }
    sombra_status_print(cb);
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
    outs(" (level=");
    { char tmp[8]; int ti=0; uint64_t v=telemetry_get_level(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char x=tmp[a];tmp[a]=tmp[b];tmp[b]=x;} outs(tmp); }
    outs(")\n");
    uint64_t show = n < 32 ? n : 32;
    uint64_t start = n - show;
    for (uint64_t i = start; i < n; i++) {
        const struct telemetry_event *e = telemetry_get(i);
        if (e) print_event(e);
    }
}

static void cmd_trace(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: trace <pid>\n"); return; }
    uint32_t pid = 0;
    const char *p = arg;
    while (*p >= '0' && *p <= '9') { pid = pid*10 + (uint32_t)(*p-'0'); p++; }
    outs("trace: pid=");
    print_u64(pid);
    outs("\n");
    uint64_t n = telemetry_count();
    uint64_t found = 0;
    for (uint64_t i = 0; i < n; i++) {
        const struct telemetry_event *e = telemetry_get(i);
        if (e && e->pid == pid) { print_event(e); found++; }
    }
    outs("  total=");
    print_u64(found);
    outs("\n");
}

static void cmd_log(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: log level <n> | log save <path>\n"); return; }
    if (strncmp(arg, "level", 5) == 0) {
        const char *p = arg + 5;
        while (*p==' '||*p=='\t') p++;
        uint16_t lvl = 0;
        while (*p >= '0' && *p <= '9') { lvl = (uint16_t)(lvl*10 + (uint16_t)(*p-'0')); p++; }
        telemetry_set_level(lvl);
        outs("log level: ");
        print_u64(lvl);
        outs("\n");
    } else if (strncmp(arg, "save", 4) == 0) {
        const char *p = arg + 4;
        while (*p==' '||*p=='\t') p++;
        if (!*p) { print_err("usage: log save <path>\n"); return; }
        if (telemetry_save(p) == 0) {
            outs("log save: "); outs(p); outs(" ok\n");
        } else {
            print_err("log save: failed\n");
        }
    } else {
        print_err("usage: log level <n> | log save <path>\n");
    }
}

static void cmd_halt(void) {
    outs("Halting...\n");
    __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604));
    for (;;) __asm__ volatile ("hlt");
}


static void cmd_sniff(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: sniff <on|off|dump|clear>\n"); return; }
    if (strcmp(arg, "on") == 0) { sniff_on(); outs("sniff: on\n"); }
    else if (strcmp(arg, "off") == 0) { sniff_off(); outs("sniff: off\n"); }
    else if (strcmp(arg, "clear") == 0) { sniff_clear(); outs("sniff: cleared\n"); }
    else if (strncmp(arg, "save", 4) == 0) {
        const char *p = arg + 4; while (*p==' '||*p=='\t') p++;
        if (!*p) { print_err("usage: sniff save <path>\n"); return; }
        if (sniff_save(p) == 0) { outs("sniff save: "); outs(p); outs(" ok\n"); }
        else print_err("sniff save: failed\n");
    }
    else if (strcmp(arg, "dump") == 0) {
        if (sniff_count() == 0) { outs("sniff: no packets\n"); return; }
        void snout(const char *t){ outs(t); outs("\n"); }
        sniff_dump_text(snout);
    } else if (strncmp(arg, "filter", 6) == 0) {
        const char *p = arg + 6; while (*p==' '||*p=='\t') p++;
        if (!*p) { print_err("usage: sniff filter <tcp|udp|icmp|ip|clear>\n"); return; }
        if (strncmp(p, "clear", 5) == 0) { sniff_set_filter(0, 0); outs("sniff: filter clear\n"); }
        else if (strncmp(p, "tcp", 3) == 0) { sniff_set_filter(6, 0); outs("sniff: filter tcp\n"); }
        else if (strncmp(p, "udp", 3) == 0) { sniff_set_filter(17, 0); outs("sniff: filter udp\n"); }
        else if (strncmp(p, "icmp", 4) == 0) { sniff_set_filter(1, 0); outs("sniff: filter icmp\n"); }
        else if (strncmp(p, "ip", 2) == 0) {
            const char *a = p + 2; while (*a==' '||*a=='\t') a++;
            if (*a) { sniff_set_filter(255, net_parse_ip(a)); outs("sniff: filter ip "); outs(a); outs("\n"); }
            else { sniff_set_filter(255, 0); outs("sniff: filter ip\n"); }
        } else print_err("usage: sniff filter <tcp|udp|icmp|ip|clear>\n");
    } else print_err("usage: sniff <on|off|dump|clear|filter ...>\n");
}

static void cmd_scan(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: scan arp [ip] | scan ports <ip> [a-b]\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    if (strncmp(arg, "arp", 3) == 0) {
        const char *p = arg + 3; while (*p==' '||*p=='\t') p++;
        uint32_t base = 0;
        if (*p) base = net_parse_ip(p); else base = net_parse_ip("10.0.2.0");
        uint32_t netbase = base & 0x00FFFFFFu;
        outs("scan arp: scanning "); 
        /* print netbase */
        for (int k=0;k<4;k++){ char nb[4]; int ni=0; uint8_t vv=(uint8_t)((netbase>>(k*8))&0xFF); if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} outs(nb); if(k<3) outs("."); }
        outs("/24\n");
        int found = 0;
        /* scan likely hosts only (bounded sweep) */
        int candidates[6] = {1,2,3,4,15,254};
        scan_reset_arp();
        for (int ci = 0; ci < 6; ci++) {
            uint32_t ipu = netbase | ((uint32_t)candidates[ci] << 24);
            uint8_t mac[6];
            if (net_arp_resolve(ipu, mac, 2) == 0) {
                found++;
                scan_record_arp(ipu, mac);
                outs("  host: ");
                uint32_t ip = ipu;
                char ib[20]; int ii=0;
                for (int k=0;k<4;k++){ char nb[4]; int ni=0; uint8_t vv=(uint8_t)((ip>>(k*8))&0xFF); if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int z=0;nb[z];z++) ib[ii++]=nb[z]; if(k<3) ib[ii++]='.'; }
                ib[ii]=0;
                outs(ib);
                outs(" -> ");
                print_mac(mac);
                outs("\n");
            }
        }
        outs("scan arp: found "); print_u64((uint64_t)found); outs(" hosts\n");
    } else if (strncmp(arg, "ports", 5) == 0) {
        const char *p = arg + 5; while (*p==' '||*p=='\t') p++;
        if (!*p) { print_err("usage: scan ports <ip> [start-end]\n"); return; }
        char ipbuf[64]; int i=0;
        while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
        while (*p==' '||*p=='\t') p++;
        uint16_t s=1, e=1024;
        if (*p) {
            /* parse start */
            uint16_t v=0; while (*p>='0' && *p<='9') { v=(uint16_t)(v*10+(*p-'0')); p++; }
            if (v>0) s=v;
            if (*p=='-') { p++; v=0; while (*p>='0' && *p<='9') { v=(uint16_t)(v*10+(*p-'0')); p++; } if (v>0) e=v; }
        }
        if (e < s) e = s;
        if (e - s > 255) e = (uint16_t)(s + 255);
        uint32_t ip = net_parse_ip(ipbuf);
        scan_result_t res[256];
        int n = scan_ports(ip, s, e, res, 256);
        if (n < 0) { outs("scan: failed\n"); return; }
        outs("scan ports: "); outs(ipbuf); outs("\n");
        for (int k=0;k<n;k++) {
            /* print port and state (0 open,1 closed,2 filtered) */
            char nb[8]; int ni=0; uint16_t vv=res[k].port; if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;}
            outs("  "); outs(nb); outs(": ");
            if (res[k].state==0) outs("OPEN");
            else if (res[k].state==1) outs("CLOSED");
            else outs("FILTERED");
            outs(" ("); 
            /* rtt */
            char rb[8]; ni=0; uint64_t rv=res[k].rtt_ticks; if(rv==0) rb[ni++]='0'; while(rv>0){rb[ni++]='0'+(rv%10);rv/=10;} rb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=rb[a];rb[a]=rb[b];rb[b]=x;}
            outs(rb); outs(" ticks)\n");
        }
    } else if (strncmp(arg, "udp", 3) == 0) {
        /* scan udp <ip> <port> */
        const char *p = arg + 3; while (*p==' '||*p=='\t') p++;
        char ipbuf[64]; int i=0;
        while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
        while (*p==' '||*p=='\t') p++;
        uint16_t port=0; while (*p>='0' && *p<='9') { port=(uint16_t)(port*10+(*p-'0')); p++; }
        if (!*ipbuf || port==0) { print_err("usage: scan udp <ip> <port>\n"); return; }
        uint32_t ip = net_parse_ip(ipbuf);
        /* send empty udp and wait */
        int sr = net_udp_send(ip, port, 12345, "", 0);
        if (sr < 0) outs("scan udp: send failed\n");
        else outs("scan udp: sent\n");
    } else {
        print_err("usage: scan arp | scan ports | scan udp\n");
    }
}

static void cmd_tcp(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: tcp <ip> <port> <text>\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char ipbuf[64]; int i=0;
    const char *p = arg;
    while (*p==' '||*p=='\t') p++;
    while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++;
    ipbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    uint16_t port=0; while (*p>='0' && *p<='9') { port=(uint16_t)(port*10+(*p-'0')); p++; }
    while (*p==' '||*p=='\t') p++;
    const char *text = p;
    if (!*ipbuf || port==0) { print_err("usage: tcp <ip> <port> <text>\n"); return; }
    uint32_t ip = net_parse_ip(ipbuf);
    int rtt=0;
    int r = tcp_connect(ip, port, text, strlen(text), &rtt);
    if (r==0) {
        outs("tcp: connected rtt="); print_u64((uint64_t)rtt); outs(" ticks\n");
        if (tcp_last_got_response()) outs("tcp: response received\n");
        else outs("tcp: timeout (no response)\n");
    }
    else outs("tcp: failed\n");
}

static void cmd_sha256(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg) arg = "";
    char out[65];
    sha256_hex((const uint8_t*)arg, strlen(arg), out);
    outs(out); outs("\n");
}
static void cmd_crc32(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg) arg = "";
    char out[9];
    crc32_hex((const uint8_t*)arg, strlen(arg), out);
    outs("crc32: "); outs(out); outs("\n");
}

static void cmd_shadow(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: shadow <on|off>\n"); return; }
    if (strcmp(arg, "on")==0) { shadow_set(1); outs("shadow: on\n"); }
    else if (strcmp(arg, "off")==0) { shadow_set(0); outs("shadow: off\n"); }
    else print_err("usage: shadow <on|off>\n");
}

static void cmd_crypt(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: crypt <enc|dec> <path> <key>\n"); return; }
    char mode[8]; int mi=0;
    const char *p = arg;
    while (*p && *p!=' ' && *p!='\t' && mi<7) mode[mi++]=*p++;
    mode[mi]='\0';
    while (*p==' '||*p=='\t') p++;
    char path[256]; int pi=0;
    while (*p && *p!=' ' && *p!='\t' && pi<255) path[pi++]=*p++;
    path[pi]='\0';
    while (*p==' '||*p=='\t') p++;
    const char *key = p;
    if (!*mode || !*path || !*key) { print_err("usage: crypt <enc|dec> <path> <key>\n"); return; }
    int r;
    if (strcmp(mode,"enc")==0) r = crypto_encrypt_file(path, key);
    else if (strcmp(mode,"dec")==0) r = crypto_decrypt_file(path, key);
    else { print_err("usage: crypt <enc|dec> <path> <key>\n"); return; }
    if (r==0) outs("crypt: ok\n"); else print_err("crypt: failed\n");
}

static void cmd_spoof(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || strncmp(arg,"arp",3)!=0) { print_err("usage: spoof arp <target> <spoofed> <count>\n"); return; }
    const char *p = arg + 3; while (*p==' '||*p=='\t') p++;
    char tbuf[64], sbuf[64]; int i=0;
    while (*p && *p!=' ' && *p!='\t' && i<63) tbuf[i++]=*p++; tbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    i=0; while (*p && *p!=' ' && *p!='\t' && i<63) sbuf[i++]=*p++; sbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    int count=5; 
    if (*p) { count=0; while (*p>='0' && *p<='9') { count=count*10+(*p-'0'); p++; } if (count<=0) count=5; }
    if (!*tbuf || !*sbuf) { print_err("usage: spoof arp <target> <spoofed> <count>\n"); return; }
    if (!shadow_get()) { print_err("spoof: shadow mode required (shadow on)\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    uint32_t tip = net_parse_ip(tbuf);
    uint32_t sip = net_parse_ip(sbuf);
    int r = arp_poison(tip, sip, count);
    if (r==0) { outs("spoof: done\n"); } else print_err("spoof: failed\n");
}

static void cmd_synflood(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: synflood <ip> <port> <count>\n"); return; }
    if (!shadow_get()) { print_err("synflood: shadow mode required\n"); return; }
    if (!net_present()) { outs("net: no NIC found\n"); return; }
    char ipbuf[64]; int i=0;
    const char *p = arg;
    while (*p==' '||*p=='\t') p++;
    while (*p && *p!=' ' && *p!='\t' && i<63) ipbuf[i++]=*p++; ipbuf[i]='\0';
    while (*p==' '||*p=='\t') p++;
    uint16_t port=0; while (*p>='0' && *p<='9') { port=(uint16_t)(port*10+(*p-'0')); p++; }
    while (*p==' '||*p=='\t') p++;
    int count=100; if (*p) { count=0; while (*p>='0' && *p<='9') { count=count*10+(*p-'0'); p++; } if (count<=0) count=100; if (count>500) count=500; }
    if (!*ipbuf || port==0) { print_err("usage: synflood <ip> <port> <count>\n"); return; }
    uint32_t ip = net_parse_ip(ipbuf);
    int r = syn_flood(ip, port, count);
    outs("synflood: sent "); print_u64((uint64_t)r); outs("\n");
}

static void process_line(void) {
    outs("\n");
    while (linelen > 0 && (line[linelen-1] == ' ' || line[linelen-1] == '\t')) linelen--;
    line[linelen] = '\0';

    if (linelen == 0) { prompt(); return; }

    if (hist_count < HIST) {
        strcpy(history[hist_count], line);
        hist_count++;
    } else {
        for (int i = 1; i < HIST; i++) strcpy(history[i-1], history[i]);
        strcpy(history[HIST-1], line);
    }
    hist_pos = hist_count;
    {
        uint32_t pid = task_current() ? (uint32_t)task_current()->id : 0;
        telemetry_emit(EVT_CMD, 2, pid, 0, 0, 0, line);
    }

    if (strcmp(line, "help") == 0) cmd_help();
    else if (strcmp(line, "about") == 0) cmd_about();
    else if (strcmp(line, "theme") == 0) { desktop_set_theme(0); outs("theme: dark\n"); }
    else if (strncmp(line, "theme ", 6) == 0) {
        const char *a = line + 6; while (*a == ' ') a++;
        if (strcmp(a, "light") == 0) { desktop_set_theme(1); outs("theme: light\n"); }
        else if (strcmp(a, "dark") == 0) { desktop_set_theme(0); outs("theme: dark\n"); }
        else print_err("usage: theme [light|dark]\n");
    }
    else if (strcmp(line, "clear") == 0) cmd_clear();
    else if (strncmp(line, "echo ", 5) == 0) cmd_echo(line + 5);
    else if (strcmp(line, "echo") == 0) outs("\n");
    else if (strcmp(line, "mem") == 0) cmd_mem();
    else if (strcmp(line, "ticks") == 0 || strcmp(line, "uptime") == 0) cmd_ticks();
    else if (strcmp(line, "tasks") == 0 || strcmp(line, "ps") == 0) cmd_tasks();
    else if (strncmp(line, "spawn ", 6) == 0) cmd_spawn(line + 6);
    else if (strcmp(line, "vm") == 0) cmd_vm();
    else if (strcmp(line, "screen") == 0) cmd_screen();
    else if (strcmp(line, "vtest") == 0) cmd_vtest();
    else if (strcmp(line, "user") == 0) cmd_user();
    else if (strncmp(line, "ls", 2) == 0) { const char *a = line + 2; while (*a == ' ') a++; cmd_ls(a); }
    else if (strncmp(line, "cat", 3) == 0) { const char *a = line + 3; while (*a == ' ') a++; cmd_cat(a); }
    else if (strncmp(line, "write ", 6) == 0) { const char *a = line + 6; while (*a == ' ') a++; cmd_write(a); }
    else if (strncmp(line, "mkdir", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_mkdir(a); }
    else if (strncmp(line, "rm", 2) == 0) { const char *a = line + 2; while (*a == ' ') a++; cmd_rm(a); }
    else if (strcmp(line, "tree") == 0) cmd_tree();
    else if (strcmp(line, "net") == 0) cmd_net();
    else if (strcmp(line, "arp") == 0) cmd_arp();
    else if (strcmp(line, "arp table") == 0) cmd_arp_table();
    else if (strncmp(line, "http", 4) == 0) { const char *a = line + 4; while (*a == ' ') a++; cmd_http(a); }
    else if (strncmp(line, "recon ", 6) == 0) {
        const char *a = line + 6; while (*a == ' ') a++;
        if (!*a) { print_err("usage: recon <ip>\n"); }
        else { void cb(const char *t){ outs(t); outs("\n"); } recon_run(net_parse_ip(a), cb); }
    }
    else if (strcmp(line, "sombra status") == 0 || strcmp(line, "shadow status") == 0) cmd_sombra_status();
    else if (strncmp(line, "ping ", 5) == 0) cmd_ping(line + 5);
    else if (strncmp(line, "udp ", 4) == 0) cmd_udp(line + 4);
    else if (strcmp(line, "events") == 0) cmd_events();
    else if (strncmp(line, "trace ", 6) == 0) cmd_trace(line + 6);
    else if (strcmp(line, "trace") == 0) cmd_trace("");
    else if (strncmp(line, "log ", 4) == 0) cmd_log(line + 4);
    else if (strcmp(line, "log") == 0) cmd_log("");
    else if (strcmp(line, "halt") == 0) cmd_halt();
    else if (strncmp(line, "sniff", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_sniff(a); }
    else if (strncmp(line, "scan", 4) == 0) { const char *a = line + 4; while (*a == ' ') a++; cmd_scan(a); }
    else if (strncmp(line, "tcp", 3) == 0) { const char *a = line + 3; while (*a == ' ') a++; cmd_tcp(a); }
    else if (strncmp(line, "spoof", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_spoof(a); }
    else if (strncmp(line, "synflood", 8) == 0) { const char *a = line + 8; while (*a == ' ') a++; cmd_synflood(a); }
    else if (strncmp(line, "sha256", 6) == 0) { const char *a = line + 6; while (*a == ' ') a++; cmd_sha256(a); }
    else if (strncmp(line, "crc32", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_crc32(a); }
    else if (strncmp(line, "crypt", 5) == 0) { const char *a = line + 5; while (*a == ' ') a++; cmd_crypt(a); }
    else if (strncmp(line, "shadow", 6) == 0) { const char *a = line + 6; while (*a == ' ') a++; cmd_shadow(a); }
    else {
        print_err("unknown command: ");
        outs(line);
        outs("\n");
    }
    prompt();
}

void kmain(void) {
    if (LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision) == false) { for (;;) __asm__ volatile ("hlt"); }
    uint64_t hhdm_offset = 0;
    if (hhdm_request.response != NULL) hhdm_offset = hhdm_request.response->offset;

    fb_info_t fbinfo;
    fbinfo.address = 0;
    if (fb_request.response != NULL && fb_request.response->framebuffer_count > 0) {
        struct limine_framebuffer *lfb = fb_request.response->framebuffers[0];
        uint64_t addr = (uint64_t)lfb->address;
        if (addr < 0xffff800000000000ULL && hhdm_offset != 0) addr += hhdm_offset;
        fbinfo.address = (void *)addr;
        fbinfo.width = lfb->width;
        fbinfo.height = lfb->height;
        fbinfo.pitch = lfb->pitch;
        fbinfo.bpp = lfb->bpp;
        fbinfo.red_shift = lfb->red_mask_shift;
        fbinfo.green_shift = lfb->green_mask_shift;
        fbinfo.blue_shift = lfb->blue_mask_shift;
    }

    serial_init();
    serial_puts("CruxOS v0.18.0\n");
    serial_puts("hhdm=");
    {
        char hx[19]; int i=0; hx[i++]='0'; hx[i++]='x';
        for (int b=60;b>=0;b-=4){ int d=(hhdm_offset>>b)&0xF; hx[i++]= (d<10)?'0'+d:'a'+d-10; }
        hx[i]='\0';
        serial_puts(hx);
        serial_puts("\n");
    }

    struct limine_memmap_response *mm = 0;
    if (memmap_request.response != NULL) mm = memmap_request.response;
    pmm_init(mm, hhdm_offset);
    heap_init();
    vm_init();
    vfs_init();
    gdt_init();
    telemetry_init();
    task_init();

    pic_init();
    for (int i = 1; i < 16; i++) pic_set_mask(i);
    idt_init();
    __asm__ volatile ("sti");
    pit_init(100);
    syscall_init();
    net_init();
    if (net_present() && e1000_irq_line() >= 0) pic_clear_mask((uint8_t)e1000_irq_line());

    serial_puts("Type 'help' for commands.\n\n");
    vga_init(&fbinfo);
    if (fbinfo.address) vm_uncache_range((uint64_t)fbinfo.address, fbinfo.width * fbinfo.height * 4);

    /* enable timer/interrupts early so splash can animate by ticks */
    pic_clear_mask(0);
    __asm__ volatile ("sti");
    desktop_boot_splash(1, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    keyboard_init();
    mouse_init();
    desktop_boot_splash(2, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    pic_clear_mask(1);
    pic_clear_mask(12);
    desktop_boot_splash(3, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_boot_splash(4, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_init();
    desktop_boot_splash(5, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_boot_splash(6, 6);
    { uint64_t t=pit_ticks(); { int g=0; while (pit_ticks()-t < 18 && g < 2000000) { g++; __asm__ volatile("nop"); } } }
    desktop_set_active(1);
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
            for (int poll = 0; poll < 2000 && !keyboard_has_char(); poll++) {
                uint8_t st;
                __asm__ volatile("inb $0x64, %0" : "=a"(st));
                if (st & 0x01) {
                    uint8_t b;
                    __asm__ volatile("inb $0x60, %0" : "=a"(b));
                    if (st & 0x20) mouse_on_byte(b);
                    else keyboard_on_scancode(b);
                } else {
                    pit_tick_soft();
                }
                __asm__ volatile("pause");
            }
            if (!keyboard_has_char()) { yield(); __asm__ volatile("pause"); }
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
                line[linelen] = '\0';
                if (!desktop_active()) { vga_backspace(); serial_puts("\b \b"); }
            }
            continue;
        }
        if (c == KEY_UP) {
            if (hist_count > 0 && hist_pos > 0) {
                hist_pos--;
                while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
                strcpy(line, history[hist_pos]);
                linelen = strlen(line);
                if (!desktop_active()) outs(line);
            }
            continue;
        }
        if (c == KEY_DOWN) {
            if (hist_pos < hist_count - 1) {
                hist_pos++;
                while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
                strcpy(line, history[hist_pos]);
                linelen = strlen(line);
                if (!desktop_active()) outs(line);
            } else {
                hist_pos = hist_count;
                while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
                linelen = 0;
                line[0] = '\0';
            }
            continue;
        }
        if (c == KEY_TAB) {
            for (int i = 0; i < 4 && linelen < LINE - 1; i++) {
                line[linelen++] = ' ';
                outc(' ');
            }
            continue;
        }
        if (c == KEY_ESC) {
            while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
            linelen = 0;
            line[0] = '\0';
            continue;
        }
        if (c >= 32 && c < 127 && linelen < LINE - 1) {
            line[linelen++] = (char)c;
            line[linelen] = '\0';
            if (!desktop_active()) outc((char)c);
        }
    }
}
