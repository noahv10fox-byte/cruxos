#ifndef VGA_H
#define VGA_H

#include <stdint.h>

typedef struct {
    void *address;
    uint64_t width;
    uint64_t height;
    uint64_t pitch;
    uint16_t bpp;
    uint8_t red_shift;
    uint8_t green_shift;
    uint8_t blue_shift;
} fb_info_t;

/* Colors (palette indices) */
#define VGA_COLOR_BLACK 0
#define VGA_COLOR_BLUE 1
#define VGA_COLOR_GREEN 2
#define VGA_COLOR_CYAN 3
#define VGA_COLOR_RED 4
#define VGA_COLOR_MAGENTA 5
#define VGA_COLOR_BROWN 6
#define VGA_COLOR_LIGHT_GREY 7
#define VGA_COLOR_DARK_GREY 8
#define VGA_COLOR_LIGHT_BLUE 9
#define VGA_COLOR_LIGHT_GREEN 10
#define VGA_COLOR_LIGHT_CYAN 11
#define VGA_COLOR_LIGHT_RED 12
#define VGA_COLOR_LIGHT_MAGENTA 13
#define VGA_COLOR_YELLOW 14
#define VGA_COLOR_WHITE 15

void vga_init(fb_info_t *fb);
void vga_clear(void);
void vga_set_attr(uint8_t fg, uint8_t bg);
void vga_putc(char c);
void vga_puts(const char *s);
void vga_backspace(void);
void vga_tick(void);

/* graphics helpers (back buffer) */
uint64_t vga_width(void);
uint64_t vga_height(void);
void vga_put_px(int x, int y, uint32_t c);
void vga_fill_rect(int x, int y, int w, int h, uint32_t c);
void vga_blend_px(int x, int y, uint32_t c, uint8_t alpha);
void vga_fill_rect_blend(int x, int y, int w, int h, uint32_t c, uint8_t alpha);
void vga_flush(void);
void vga_flush_rect(int x, int y, int w, int h);
void vga_draw_char(int x, int y, char ch, uint32_t fg, int scale);
void vga_draw_text(int x, int y, const char *s, uint32_t fg, int scale);

#endif