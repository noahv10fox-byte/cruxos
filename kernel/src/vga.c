#include "vga.h"
#include "font8x16.h"
#include "pmm.h"
#include "pit.h"
#include <stdint.h>
#include <stddef.h>

static fb_info_t *fb = 0;
static uint32_t *back = 0;
static uint64_t W = 0, H = 0, pitch_px = 0;
static int cols = 0, rows = 0;
static int cursor_row = 0, cursor_col = 0;
static uint8_t attr = (VGA_COLOR_LIGHT_GREY) | (VGA_COLOR_BLUE << 4);
static int cursor_visible = 1;

static const uint32_t palette[16] = {
    0x1a1a2e, 0x1a2744, 0x2d6a4f, 0x1b9aaa,
    0xc0392b, 0x9b59b6, 0x7f5539, 0xc0c0c0,
    0x555555, 0x64b5f6, 0x69f0ae, 0x4dd0e1,
    0xff6b6b, 0xf48fb1, 0xffd54f, 0xffffff,
};

static char grid_char[64][160];
static uint8_t grid_attr[64][160];

static inline void put_px(int x, int y, uint32_t c) {
    if (x < 0 || y < 0 || x >= (int)W || y >= (int)H) return;
    back[y * (int)pitch_px + x] = c;
}

static void draw_cell(int row, int col) {
    if (row < 0 || col < 0 || row >= rows || col >= cols) return;
    char ch = grid_char[row][col];
    uint8_t a = grid_attr[row][col];
    uint32_t fg = palette[a & 0x0F];
    uint32_t bg = palette[(a >> 4) & 0x0F];
    int is_cursor = (row == cursor_row && col == cursor_col);
    int gi = (unsigned char)ch;
    if (gi < 32 || gi > 126) gi = 32;
    const uint8_t *glyph = font8x16_glyph((char)gi);
    for (int yy = 0; yy < 16; yy++) {
        unsigned char bits = glyph[yy];
        for (int xx = 0; xx < 8; xx++) {
            uint32_t color = (bits & (1 << xx)) ? fg : bg;
            if (is_cursor && cursor_visible && xx < 2) color = fg;
            put_px(col * 8 + xx, row * 16 + yy, color);
        }
    }
}

static void flush_cell(int row, int col) {
    if (!back || !fb) return;
    if (row < 0 || col < 0 || row >= rows || col >= cols) return;
    int x0 = col * 8, y0 = row * 16;
    for (int yy = 0; yy < 16; yy++) {
        uint32_t *src = &back[(y0 + yy) * (int)pitch_px + x0];
        uint8_t *d = (uint8_t *)fb->address + (y0 + yy) * fb->pitch + x0 * (fb->bpp == 24 ? 3 : 4);
        for (int xx = 0; xx < 8; xx++) {
            uint32_t p = src[xx];
            uint32_t pix = ((p & 0xFF) << fb->blue_shift) |
                           (((p >> 8) & 0xFF) << fb->green_shift) |
                           (((p >> 16) & 0xFF) << fb->red_shift);
            if (fb->bpp == 24) {
                d[xx * 3 + 0] = (pix >> 0) & 0xFF;
                d[xx * 3 + 1] = (pix >> 8) & 0xFF;
                d[xx * 3 + 2] = (pix >> 16) & 0xFF;
            } else {
                *(uint32_t *)(d + xx * 4) = pix;
            }
        }
    }
}

static void flush(void) {
    uint8_t *dst = (uint8_t *)fb->address;
    uint64_t byte_pitch = fb->pitch;
    int bpp = fb->bpp;
    for (int y = 0; y < (int)H; y++) {
        uint32_t *src = &back[y * (int)pitch_px];
        uint8_t *d = dst + y * byte_pitch;
        for (int x = 0; x < (int)W; x++) {
            uint32_t p = src[x];
            uint32_t pix = ((p & 0xFF) << fb->blue_shift) |
                           (((p >> 8) & 0xFF) << fb->green_shift) |
                           (((p >> 16) & 0xFF) << fb->red_shift);
            if (bpp == 32) {
                *(uint32_t *)(d + x * 4) = pix;
            } else if (bpp == 24) {
                d[x*3 + 0] = (pix >> 0) & 0xFF;
                d[x*3 + 1] = (pix >> 8) & 0xFF;
                d[x*3 + 2] = (pix >> 16) & 0xFF;
            } else {
                *(uint32_t *)(d + x * 4) = pix;
            }
        }
    }
}

void vga_init(fb_info_t *f) {
    fb = f;
    if (!fb || !fb->address) return;
    W = fb->width;
    H = fb->height;
    pitch_px = W; /* back buffer stride in pixels (32bpp) */
    cols = (int)(W / 8);
    rows = (int)(H / 16);
    if (cols > 160) cols = 160;
    if (rows > 64) rows = 64;
    size_t bytes = (size_t)(H * pitch_px * sizeof(uint32_t));
    uint64_t frames = (bytes + 4095) / 4096;
    back = (uint32_t *)pmm_alloc_contiguous(frames);
    if (!back) return;
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            grid_char[r][c] = ' ';
            grid_attr[r][c] = attr;
        }
    cursor_row = 0; cursor_col = 0;
    vga_clear();
}

void vga_clear(void) {
    if (!back) return;
    attr = (VGA_COLOR_LIGHT_GREY) | (VGA_COLOR_BLUE << 4);
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            grid_char[r][c] = ' ';
            grid_attr[r][c] = attr;
        }
    cursor_row = 0; cursor_col = 0;
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++)
            draw_cell(r, c);
    flush();
}

void vga_set_attr(uint8_t fg, uint8_t bg) {
    attr = fg | (bg << 4);
}

static void scroll(void) {
    if (!back) return;
    for (int r = 1; r < rows; r++)
        for (int c = 0; c < cols; c++) {
            grid_char[r-1][c] = grid_char[r][c];
            grid_attr[r-1][c] = grid_attr[r][c];
        }
    for (int c = 0; c < cols; c++) {
        grid_char[rows-1][c] = ' ';
        grid_attr[rows-1][c] = attr;
    }
    cursor_row = rows - 1;
    cursor_col = 0;
    for (int r = 0; r < rows; r++)
        for (int c = 0; c < cols; c++)
            draw_cell(r, c);
    flush();
}

void vga_putc(char c) {
    if (!back) return;
    int old_row = cursor_row, old_col = cursor_col;
    if (c == '\n') {
        cursor_col = 0;
        cursor_row++;
        if (cursor_row >= rows) { scroll(); return; }
    } else if (c == '\b') {
        if (cursor_col > 0) cursor_col--;
        else if (cursor_row > 0) { cursor_row--; cursor_col = cols - 1; }
        grid_char[cursor_row][cursor_col] = ' ';
        grid_attr[cursor_row][cursor_col] = attr;
    } else if (c == '\t') {
        int spaces = 8 - (cursor_col % 8);
        for (int i = 0; i < spaces; i++) vga_putc(' ');
        return;
    } else if (c == '\r') {
        return;
    } else {
        if (cursor_row < rows && cursor_col < cols) {
            grid_char[cursor_row][cursor_col] = c;
            grid_attr[cursor_row][cursor_col] = attr;
        }
        cursor_col++;
        if (cursor_col >= cols) {
            cursor_col = 0;
            cursor_row++;
            if (cursor_row >= rows) { scroll(); return; }
        }
    }
    draw_cell(old_row, old_col);
    if (old_row != cursor_row || old_col != cursor_col) draw_cell(cursor_row, cursor_col);
    flush_cell(old_row, old_col);
    if (old_row != cursor_row || old_col != cursor_col) flush_cell(cursor_row, cursor_col);
}

void vga_puts(const char *s) {
    while (*s) vga_putc(*s++);
}

void vga_backspace(void) {
    vga_putc('\b');
}

uint64_t vga_width(void) { return W; }
uint64_t vga_height(void) { return H; }

void vga_put_px(int x, int y, uint32_t c) { put_px(x, y, c); }
uint32_t vga_get_px(int x, int y) { if (!back || x<0||y<0||x>=(int)W||y>=(int)H) return 0; return back[y*(int)pitch_px + x]; }

void vga_fill_rect(int x, int y, int w, int h, uint32_t c) {
    if (!back) return;
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++)
            put_px(xx, yy, c);
}



void vga_blend_px(int x, int y, uint32_t c, uint8_t alpha) {
    if (!back) return;
    if (x < 0 || y < 0 || x >= (int)W || y >= (int)H) return;
    uint32_t dst = back[y*(int)pitch_px + x];
    uint8_t dr = (dst>>16)&0xFF, dg=(dst>>8)&0xFF, db=dst&0xFF;
    uint8_t sr = (c>>16)&0xFF, sg=(c>>8)&0xFF, sb=c&0xFF;
    uint8_t r = (sr*alpha + dr*(255-alpha))/255;
    uint8_t g = (sg*alpha + dg*(255-alpha))/255;
    uint8_t b = (sb*alpha + db*(255-alpha))/255;
    back[y*(int)pitch_px + x] = (r<<16)|(g<<8)|b;
}

void vga_fill_rect_blend(int x, int y, int w, int h, uint32_t c, uint8_t alpha) {
    if (!back) return;
    for (int yy=y; yy<y+h; yy++)
        for (int xx=x; xx<x+w; xx++)
            vga_blend_px(xx, yy, c, alpha);
}

void vga_flush(void) { flush(); }

void vga_draw_char(int x, int y, char ch, uint32_t fg, int scale) {
    int gi = (unsigned char)ch; if (gi < 32 || gi > 126) gi = 32;
    const uint8_t *glyph = font8x16_glyph((char)gi);
    for (int yy = 0; yy < 16; yy++) {
        unsigned char bits = glyph[yy];
        for (int xx = 0; xx < 8; xx++) {
            if (bits & (1 << xx)) {
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++)
                        put_px(x + xx * scale + sx, y + yy * scale + sy, fg);
            }
        }
    }
}

void vga_draw_text(int x, int y, const char *s, uint32_t fg, int scale) {
    int cx = x;
    while (*s) { vga_draw_char(cx, y, *s, fg, scale); cx += 8 * scale; s++; }
}

void vga_flush_rect(int x, int y, int w, int h) {
    if (!back || !fb) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > (int)W) w = (int)W - x;
    if (y + h > (int)H) h = (int)H - y;
    if (w <= 0 || h <= 0) return;
    int bpp = fb->bpp;
    uint8_t *dst = (uint8_t *)fb->address;
    for (int yy = y; yy < y + h; yy++) {
        uint32_t *src = &back[yy * (int)pitch_px + x];
        uint8_t *d = dst + yy * fb->pitch + x * (bpp == 24 ? 3 : 4);
        for (int xx = 0; xx < w; xx++) {
            uint32_t p = src[xx];
            uint32_t pix = ((p & 0xFF) << fb->blue_shift) |
                           (((p >> 8) & 0xFF) << fb->green_shift) |
                           (((p >> 16) & 0xFF) << fb->red_shift);
            if (bpp == 32) *(uint32_t *)(d + xx*4) = pix;
            else if (bpp == 24) { d[xx*3]=pix&0xFF; d[xx*3+1]=(pix>>8)&0xFF; d[xx*3+2]=(pix>>16)&0xFF; }
            else *(uint32_t *)(d + xx*4) = pix;
        }
    }
}

void vga_tick(void) {
    if (!back) return;
    static uint64_t last = 0;
    uint64_t t = pit_ticks();
    if (t - last < 50) return;
    last = t;
    cursor_visible = !cursor_visible;
    draw_cell(cursor_row, cursor_col);
    flush_cell(cursor_row, cursor_col);
}