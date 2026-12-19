#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdnoreturn.h>

#include "limine.h"

__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] = { 0xf9562b2d5c95a6c8, 0x6a7b384944536bdc, 4 };

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_requests_start_marker[] = { 0xf6b8f4b39de7d1ae, 0xfab91a6940fcb9cf };

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = { 0xadc0e0531bb10d03, 0x9572709f31764c62 };

__attribute__((used, section(".limine_requests")))
static volatile struct limine_memmap_request memmap_request = {
    .id = LIMINE_MEMMAP_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests")))
static volatile struct limine_hhdm_request hhdm_request = {
    .id = LIMINE_HHDM_REQUEST_ID,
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
#include "linux_syscall.h"
#include "vfs.h"
#include "user_hello_blob.h"
#include "linux_hello_blob.h"
#include "pci.h"
#include "e1000.h"
#include "net.h"
#include "net_tools.h"
#include "sombra.h"
#include "recon.h"
#include "telemetry.h"
#include "mouse.h"
#include "rtc.h"
#include "rng.h"

extern uint8_t _kernel_start[];
extern uint8_t _kernel_end[];
extern uint8_t _bss_end[];

static inline int streq(const char *a, const char *b) {
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return *a == *b;
}

static inline int starts_with(const char *s, const char *p) {
    while (*p) { if (*s++ != *p++) return 0; }
    return 1;
}

static void print_hex32(uint32_t v) {
    char buf[11]; buf[0]='0'; buf[1]='x';
    const char *h="0123456789abcdef";
    for(int i=0;i<8;i++) buf[2+i]=h[(v>>(28-i*4))&0xF];
    buf[10]=0; vga_print(buf);
}
static void print_hex64(uint64_t v) {
    char buf[19]; buf[0]='0'; buf[1]='x';
    const char *h="0123456789abcdef";
    for(int i=0;i<16;i++) buf[2+i]=h[(v>>(60-i*4))&0xF];
    buf[18]=0; vga_print(buf);
}
static void print_dec(uint64_t v) {
    char buf[21]; int i=0; if(v==0){vga_putc('0'); return;}
    while(v>0){ buf[i++]='0'+(v%10); v/=10; }
    while(i--) vga_putc(buf[i]);
}
static void print_hex8(uint8_t v) {
    const char *h="0123456789abcdef";
    char buf[3]; buf[0]=h[(v>>4)&0xF]; buf[1]=h[v&0xF]; buf[2]=0; vga_print(buf);
}
static void print_hex16(uint16_t v) {
    char buf[5];
    const char *h="0123456789abcdef";
    for(int i=0;i<4;i++) buf[i]=h[(v>>(12-i*4))&0xF];
    buf[4]=0; vga_print(buf);
}

static void log_ok(const char *msg) { vga_set_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK); vga_print("[  OK  ] "); vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK); vga_println(msg); }
static void log_info(const char *msg) { vga_set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK); vga_print("[ INFO ] "); vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK); vga_println(msg); }
static void log_bad(const char *msg) { vga_set_color(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLACK); vga_print("[ FAIL ] "); vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK); vga_println(msg); }
static void log_stage(const char *msg) { vga_set_color(VGA_COLOR_YELLOW, VGA_COLOR_BLACK); vga_print("[STAGE ] "); vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK); vga_println(msg); }

static void serial_hex64(uint64_t v) {
    const char *h="0123456789abcdef";
    serial_puts("0x");
    for(int i=0;i<16;i++){ char c[2]={h[(v>>(60-i*4))&0xF],0}; serial_puts(c);} 
}
static void serial_dec(uint64_t v) {
    char buf[21]; int i=0; if(v==0){serial_puts("0"); return;}
    while(v>0){ buf[i++]='0'+(v%10); v/=10; }
    char out[22]; int j=0; while(i--) out[j++]=buf[i]; out[j]=0; serial_puts(out);
}

static inline void outb(uint16_t port, uint8_t v){ __asm__ volatile ("outb %0,%1"::"a"(v),"Nd"(port)); }
static inline uint8_t inb(uint16_t port){ uint8_t r; __asm__ volatile("inb %1,%0":"=a"(r):"Nd"(port)); return r; }
static inline void outw(uint16_t port, uint16_t v){ __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(port)); }
static inline uint16_t inw(uint16_t port){ uint16_t r; __asm__ volatile("inw %1,%0":"=a"(r):"Nd"(port)); return r; }
static inline void outl(uint16_t port, uint32_t v){ __asm__ volatile("outl %0,%1"::"a"(v),"Nd"(port)); }
static inline uint32_t inl(uint16_t port){ uint32_t r; __asm__ volatile("inl %1,%0":"=a"(r):"Nd"(port)); return r; }
static inline void io_wait(void){ outb(0x80,0); }
static inline void cli(void){ __asm__ volatile("cli"); }
static inline void sti(void){ __asm__ volatile("sti"); }
static inline void hlt(void){ __asm__ volatile("hlt"); }

static void qemu_exit(uint32_t code) { outb(0xF4, (uint8_t)code); }
static void shutdown(void) { outw(0x604, 0x2000); outw(0xB004, 0x2000); for(;;) hlt(); }
static void reboot(void) { uint8_t good=0x02; while(good&0x02) good=inb(0x64); outb(0x64,0xFE); for(;;) hlt(); }

static inline uint64_t rdtsc(void){ uint32_t lo,hi; __asm__ volatile("rdtsc":"=a"(lo),"=d"(hi)); return ((uint64_t)hi<<32)|lo; }
static inline uint64_t rdmsr(uint32_t msr){ uint32_t lo,hi; __asm__ volatile("rdmsr":"=a"(lo),"=d"(hi):"c"(msr)); return ((uint64_t)hi<<32)|lo; }
static inline void wrmsr(uint32_t msr, uint64_t v){ uint32_t lo=(uint32_t)v, hi=(uint32_t)(v>>32); __asm__ volatile("wrmsr"::"a"(lo),"d"(hi),"c"(msr)); }
static inline uint64_t rcr2(void){ uint64_t v; __asm__ volatile("mov %%cr2,%0":"=r"(v)); return v; }
static inline uint64_t rcr3(void){ uint64_t v; __asm__ volatile("mov %%cr3,%0":"=r"(v)); return v; }

static volatile uint32_t timer_ticks = 0;
static void sleep_ticks(uint32_t t) { uint32_t end = timer_ticks + t; while (timer_ticks < end) hlt(); }

static void memzero(void *p, size_t n){ uint8_t *b=(uint8_t*)p; for(size_t i=0;i<n;i++) b[i]=0; }
static void *memcpy_local(void *d, const void *s, size_t n){ uint8_t *dd=(uint8_t*)d; const uint8_t *ss=(const uint8_t*)s; for(size_t i=0;i<n;i++) dd[i]=ss[i]; return d; }

static char kbd_getchar(void) {
    for (;;) {
        /* drain mouse packets if any */
        mouse_poll();
        if (keyboard_has_char()) return keyboard_getchar();
        __asm__ volatile("hlt");
    }
}

static void read_line(char *buf, size_t max) {
    size_t n = 0;
    while (n + 1 < max) {
        char c = kbd_getchar();
        if (c == '\n') { vga_putc('\n'); break; }
        if (c == '\b') {
            if (n > 0) {
                n--;
                int x = vga_get_cursor_x();
                int y = vga_get_cursor_y();
                if (x > 0) vga_set_cursor(x - 1, y);
                else if (y > 0) vga_set_cursor(79, y - 1);
                vga_putc(' ');
                if (x > 0) vga_set_cursor(x - 1, y);
                else if (y > 0) vga_set_cursor(79, y - 1);
            }
            continue;
        }
        buf[n++] = c;
        vga_putc(c);
    }
    buf[n] = 0;
}

static void prompt(void) {
    vga_set_color(VGA_COLOR_LIGHT_GREEN, VGA_COLOR_BLACK);
    vga_print("ciberespai");
    vga_set_color(VGA_COLOR_WHITE, VGA_COLOR_BLACK);
    vga_print("$ ");
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
}

static void banner(void) {
    vga_set_color(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLACK);
    vga_println("  ____ _ _                          _ ");
    vga_println(" / ___(_) |__   ___ _ __ ___ _ __  (_)");
    vga_println("| |   | | '_ \\ / _ \\ '__/ _ \\ '_ \\ | |");
    vga_println("| |___| | |_) |  __/ | |  __/ |_) || |");
    vga_println(" \\____|_|_.__/ \\___|_|  \\___| .__/ |_|");
    vga_println("                            |_|       ");
    vga_set_color(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLACK);
    vga_println("CruxOS v0.22.0  |  Phase 18 closed  |  Phase 19 in progress");
    vga_println("Type 'help' for commands.");
    vga_println("");
}

static int uptime_seconds(void) { return (int)(timer_ticks / 100); }

static const char *memmap_type_name(uint64_t t) {
    switch (t) {
        case LIMINE_MEMMAP_USABLE: return "USABLE";
        case LIMINE_MEMMAP_RESERVED: return "RESERVED";
        case LIMINE_MEMMAP_ACPI_RECLAIMABLE: return "ACPI_RECLAIM";
        case LIMINE_MEMMAP_ACPI_NVS: return "ACPI_NVS";
        case LIMINE_MEMMAP_BAD_MEMORY: return "BAD";
        case LIMINE_MEMMAP_BOOTLOADER_RECLAIMABLE: return "BOOT_RECLAIM";
        case LIMINE_MEMMAP_EXECUTABLE_AND_MODULES: return "KERNEL+MODS";
        case LIMINE_MEMMAP_FRAMEBUFFER: return "FRAMEBUFFER";
        default: return "UNKNOWN";
    }
}
