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

__attribute__((used, section(".limine_requests")))
static volatile struct limine_module_request module_request = {
    .id = LIMINE_MODULE_REQUEST_ID,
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
#include "desktop.h"
#include "crypto.h"
#include "rtc.h"
#include "rng.h"
#include "init.h"
#include "ata.h"
#include "persist.h"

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
