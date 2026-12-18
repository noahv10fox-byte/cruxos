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
    outs("  fps    - current render fps\n");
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
    outs("  recon <ip> - ping, arp and common-port scan (banner grab)\n");
    outs("  dns <ip> [name] / nslookup <name> - DNS query\n");
    outs("  sniff stats - protocol counters\n");
    outs("  crack <hash> [words...] - sha256 wordlist demo\n");
    outs("  arp table - show ARP cache\n");
    outs("  sombra status - Sombra summary\n");
    outs("  scan arp [baseip] - ARP host scan\n");
    outs("  scan ports <ip> [start-end] - TCP SYN scan\n");
    outs("  tcp <ip> <port> <text> - TCP connect and send\n");
    outs("  spoof arp <target> <spoofed> <count> - ARP poison (shadow)\n");
    outs("  synflood <ip> <port> <count> - SYN flood (shadow)\n");
    outs("  traceroute <ip> - 5 hops max, bounded\n");
    outs("  ports <ip> [start-end] - small port scan summary\n");
    outs("  banner <ip> <port> - read first service bytes\n");
    outs("  banner show - show last banner\n");
    outs("  sniff save <path> - save captured packets to VFS\n");
    outs("  sniff clear - clear packets and counters\n");
    outs("  sha256 <text> - SHA-256 hash\n");
    outs("  crc32 <text> - CRC32 hash\n");
    outs("  crypt <enc|dec> <path> <key> - RC4 file encrypt/decrypt\n");
    outs("  shadow <on|off> - toggle shadow mode\n");
    outs("  halt   - power off\n");
}

static void cmd_about(void) {
    outs("CruxOS v0.21.0\n");
    outs("Freestanding x86_64 kernel, Limine boot, QEMU.\n");
    outs("Phase 17: smooth desktop, wallpapers, banner, sniff tools.\n");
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

static void cmd_fps(void) {
    extern int desktop_fps(void);
    int f = desktop_fps();
    outs("fps: ");
    char tmp[16]; int ti=0; int v=f; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
    outs(tmp);
    outs("\n");
}

static void cmd_wallpaper(const char *arg) {
    while (arg && (*arg==' '||*arg=='\t')) arg++;
    if (!arg || !*arg) { print_err("usage: wallpaper <0..15>\n"); return; }
    int n=0; const char *p=arg; while (*p>='0' && *p<='9') { n=n*10+(*p-'0'); p++; }
    extern void desktop_set_wallpaper(int);
    desktop_set_wallpaper(n);
    outs("wallpaper: "); 
    char tmp[8]; int ti=0; int v=n; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]='\0'; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
    outs(tmp); outs("\n");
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
