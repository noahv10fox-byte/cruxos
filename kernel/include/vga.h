#pragma once
#include <stdint.h>

extern uint64_t W, H;
void vga_init(void);
void vga_clear(void);
void vga_putc(char c);
void vga_puts(const char *s);
void vga_backspace(void);
uint64_t vga_width(void);
uint64_t vga_height(void);
void vga_put_px(int x, int y, uint32_t c);
uint32_t vga_get_px(int x, int y);
void vga_fill_rect(int x, int y, int w, int h, uint32_t c);
void vga_fill_rect_blend(int x, int y, int w, int h, uint32_t c, uint8_t alpha);
void vga_blend_px(int x, int y, uint32_t c, uint8_t alpha);
void vga_draw_text(int x, int y, const char *s, uint32_t color, int scale);
void vga_flush(void);
