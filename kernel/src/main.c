#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "vga.h"
#include "serial.h"
#include "keyboard.h"

static int strcmp(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return (unsigned char)*a - (unsigned char)*b; }
static int strncmp(const char *a, const char *b, size_t n) { for (size_t i = 0; i < n; i++) { if (a[i] != b[i]) return (unsigned char)a[i] - (unsigned char)b[i]; if (a[i] == 0) return 0; } return 0; }
static size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static char *strcpy(char *d, const char *s) { char *r = d; while ((*d++ = *s++)); return r; }

#define LINE 256
#define HIST 16
static char line[LINE];
static int linelen = 0;
static char history[HIST][LINE];
static int hist_count = 0;
static int hist_pos = 0;

static void outc(char c) { vga_putc(c); serial_putc(c); }
static void outs(const char *s) { vga_puts(s); serial_puts(s); }

static void prompt(void) {
    vga_set_attr(VGA_COLOR_LIGHT_CYAN, VGA_COLOR_BLUE);
    outs("crux> ");
    vga_set_attr(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLUE);
}
static void cmd_help(void) { outs("Commands:\n  help   - list commands\n  about  - CruxOS info\n  clear  - clear screen\n  echo   - print text\n  halt   - power off\n"); }
static void cmd_about(void) { outs("CruxOS v0.2.0\nFreestanding x86_64 kernel, Limine boot, QEMU.\nPhase 1: screen and keyboard.\n"); }
static void cmd_clear(void) { vga_clear(); serial_puts("\033[2J\033[H"); }
static void cmd_echo(const char *arg) { outs(arg); outs("\n"); }
static void cmd_halt(void) { outs("Halting...\n"); __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604)); for (;;) __asm__ volatile ("hlt"); }

static void process_line(void) {
    outs("\n");
    while (linelen > 0 && (line[linelen-1] == ' ' || line[linelen-1] == '\t')) linelen--;
    line[linelen] = '\0';
    if (linelen == 0) { prompt(); return; }
    if (hist_count < HIST) { strcpy(history[hist_count], line); hist_count++; }
    else { for (int i = 1; i < HIST; i++) strcpy(history[i-1], history[i]); strcpy(history[HIST-1], line); }
    hist_pos = hist_count;
    if (strcmp(line, "help") == 0) cmd_help();
    else if (strcmp(line, "about") == 0) cmd_about();
    else if (strcmp(line, "clear") == 0) cmd_clear();
    else if (strncmp(line, "echo ", 5) == 0) cmd_echo(line + 5);
    else if (strcmp(line, "echo") == 0) outs("\n");
    else if (strcmp(line, "halt") == 0) cmd_halt();
    else { vga_set_attr(VGA_COLOR_LIGHT_RED, VGA_COLOR_BLUE); outs("unknown command: "); outs(line); outs("\n"); vga_set_attr(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLUE); }
    prompt();
}

void kmain(void) {
    serial_init();
    vga_init();
    vga_clear();
    vga_set_attr(VGA_COLOR_LIGHT_BLUE, VGA_COLOR_BLUE);
    outs("CruxOS v0.2.0\nType 'help' for commands.\n\n");
    vga_set_attr(VGA_COLOR_LIGHT_GREY, VGA_COLOR_BLUE);
    keyboard_init();
    prompt();
    for (;;) {
        if (!keyboard_has_char()) { __asm__ volatile ("hlt"); continue; }
        char c = keyboard_getc();
        if (c == KEY_ENTER) { process_line(); linelen = 0; continue; }
        if (c == KEY_BACKSPACE) {
            if (linelen > 0) { linelen--; line[linelen] = '\0'; vga_backspace(); serial_puts("\b \b"); }
            continue;
        }
        if (c == KEY_UP) {
            if (hist_count > 0 && hist_pos > 0) {
                hist_pos--;
                while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
                strcpy(line, history[hist_pos]); linelen = strlen(line); outs(line);
            }
            continue;
        }
        if (c == KEY_DOWN) {
            if (hist_pos < hist_count - 1) {
                hist_pos++;
                while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
                strcpy(line, history[hist_pos]); linelen = strlen(line); outs(line);
            } else {
                hist_pos = hist_count;
                while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
                linelen = 0; line[0] = '\0';
            }
            continue;
        }
        if (c == KEY_TAB) {
            for (int i = 0; i < 4 && linelen < LINE - 1; i++) { line[linelen++] = ' '; outc(' '); }
            continue;
        }
        if (c == KEY_ESC) {
            while (linelen > 0) { linelen--; vga_backspace(); serial_puts("\b \b"); }
            linelen = 0; line[0] = '\0';
            continue;
        }
        if (c >= 32 && c < 127 && linelen < LINE - 1) {
            line[linelen++] = c; line[linelen] = '\0'; outc(c);
        }
    }
}
