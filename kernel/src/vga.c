#include "vga.h"
#include <stdint.h>

#define VGA_WIDTH 80
#define VGA_HEIGHT 25
#define VGA_MEMORY 0xB8000
static uint64_t hhdm = 0;

static uint16_t *vga_buf(void) { return (uint16_t *)(hhdm + VGA_MEMORY); }
static int cursor_row = 0;
static int cursor_col = 0;
static uint8_t attr = (VGA_COLOR_LIGHT_GREY) | (VGA_COLOR_BLUE << 4);

static void map_vga(void) {
    uint64_t cr3;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3));
    cr3 &= ~0xFFFULL;
    uint64_t *pml4 = (uint64_t *)(hhdm + cr3);
    if (!(pml4[0] & 1)) return;
    uint64_t *pdpt = (uint64_t *)(hhdm + (pml4[0] & ~0xFFFULL));
    if (!(pdpt[0] & 1)) return;
    uint64_t *pd = (uint64_t *)(hhdm + (pdpt[0] & ~0xFFFULL));
    if (pd[0] & (1ULL << 7)) return;
    if (!(pd[0] & 1)) return;
    uint64_t *pt = (uint64_t *)(hhdm + (pd[0] & ~0xFFFULL));
    pt[0xB8] = VGA_MEMORY | 0x3;
    __asm__ volatile ("invlpg (%0)" : : "r"((void *)VGA_MEMORY) : "memory");
}

static void update_cursor(void) {
    uint16_t pos = (uint16_t)(cursor_row * VGA_WIDTH + cursor_col);
    __asm__ volatile ("outb %0, %1" : : "a"((uint8_t)0x0F), "Nd"((uint16_t)0x3D4));
    __asm__ volatile ("outb %0, %1" : : "a"((uint8_t)(pos & 0xFF)), "Nd"((uint16_t)0x3D5));
    __asm__ volatile ("outb %0, %1" : : "a"((uint8_t)0x0E), "Nd"((uint16_t)0x3D4));
    __asm__ volatile ("outb %0, %1" : : "a"((uint8_t)((pos >> 8) & 0xFF)), "Nd"((uint16_t)0x3D5));
}

void vga_init(uint64_t o) {
    hhdm = o;
    if (hhdm == 0) return;
    map_vga();
    vga_clear();
}

void vga_clear(void) {
    if (hhdm == 0) return;
    for (int i = 0; i < VGA_WIDTH * VGA_HEIGHT; i++)
        vga_buf()[i] = (uint16_t)' ' | ((uint16_t)attr << 8);
    cursor_row = 0;
    cursor_col = 0;
    update_cursor();
}

void vga_set_attr(uint8_t fg, uint8_t bg) {
    if (hhdm == 0) return;
    attr = fg | (bg << 4);
}

static void scroll(void) {
    if (hhdm == 0) return;
    for (int i = 0; i < (VGA_HEIGHT - 1) * VGA_WIDTH; i++)
        vga_buf()[i] = vga_buf()[i + VGA_WIDTH];
    for (int i = (VGA_HEIGHT - 1) * VGA_WIDTH; i < VGA_HEIGHT * VGA_WIDTH; i++)
        vga_buf()[i] = (uint16_t)' ' | ((uint16_t)attr << 8);
    cursor_row = VGA_HEIGHT - 1;
    cursor_col = 0;
}

void vga_putc(char c) {
    if (hhdm == 0) return;
    if (c == '\n') {
        cursor_col = 0;
        cursor_row++;
        if (cursor_row >= VGA_HEIGHT) scroll();
        update_cursor();
        return;
    }
    if (c == '\b') {
        if (cursor_col > 0) cursor_col--;
        else if (cursor_row > 0) { cursor_row--; cursor_col = VGA_WIDTH - 1; }
        vga_buf()[cursor_row * VGA_WIDTH + cursor_col] = (uint16_t)' ' | ((uint16_t)attr << 8);
        update_cursor();
        return;
    }
    if (c == '\t') {
        int spaces = 8 - (cursor_col % 8);
        for (int i = 0; i < spaces; i++) vga_putc(' ');
        return;
    }
    if (c == '\r') return;

    vga_buf()[cursor_row * VGA_WIDTH + cursor_col] = (uint16_t)(unsigned char)c | ((uint16_t)attr << 8);
    cursor_col++;
    if (cursor_col >= VGA_WIDTH) {
        cursor_col = 0;
        cursor_row++;
        if (cursor_row >= VGA_HEIGHT) scroll();
    }
    update_cursor();
}

void vga_puts(const char *s) {
    while (*s) vga_putc(*s++);
}

void vga_backspace(void) {
    vga_putc('\b');
}
