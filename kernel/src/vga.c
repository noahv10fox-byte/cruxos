#include "vga.h"
#include <stdint.h>
#include <stddef.h>

static fb_info_t *fb = 0;
static uint32_t *back = 0;
static uint64_t W = 0, H = 0, pitch_px = 0;
static int cols = 0, rows = 0;
static int cursor_row = 0, cursor_col = 0;
static uint8_t attr = (VGA_COLOR_LIGHT_GREY) | (VGA_COLOR_BLUE << 4);
static int cursor_visible = 1;
static uint32_t tick_counter = 0;

static const unsigned char font8x16[128][16] = {
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
    { 0x00, 0x00, 0x7E, 0x81, 0xA5, 0x81, 0x81, 0xBD, 0x99, 0x81, 0x81, 0x7E, 0x00, 0x00, 0x00, 0x00 },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 }
};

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
    if (gi > 127) gi = 0;
    for (int yy = 0; yy < 16; yy++) {
        unsigned char bits = font8x16[gi][yy];
        for (int xx = 0; xx < 8; xx++) {
            uint32_t color;
            if (is_cursor && cursor_visible) {
                color = fg;
            } else {
                color = (bits & (1 << (7 - xx))) ? fg : bg;
            }
            put_px(col * 8 + xx, row * 16 + yy, color);
        }
    }
}

static void flush(void) {
    uint8_t *dst = (uint8_t *)fb->address;
    uint64_t byte_pitch = fb->pitch;
    for (int y = 0; y < (int)H; y++) {
        uint32_t *src = &back[y * (int)pitch_px];
        uint8_t *d = dst + y * byte_pitch;
        for (int x = 0; x < (int)W; x++) {
            uint32_t p = src[x];
            uint32_t pix = ((p & 0xFF) << fb->blue_shift) |
                           (((p >> 8) & 0xFF) << fb->green_shift) |
                           (((p >> 16) & 0xFF) << fb->red_shift);
            *(uint32_t *)(d + x * 4) = pix;
        }
    }
}

void vga_init(fb_info_t *f) {
    fb = f;
    if (!fb || !fb->address) return;
    W = fb->width;
    H = fb->height;
    pitch_px = fb->pitch / 4;
    if (pitch_px == 0) pitch_px = W;
    cols = (int)(W / 8);
    rows = (int)(H / 16);
    if (cols > 160) cols = 160;
    if (rows > 64) rows = 64;
    static uint32_t pool[1920 * 1080];
    back = pool;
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
    if (cursor_row >= 0 && cursor_row < rows && cursor_col >= 0 && cursor_col < cols) {
        int saved = cursor_visible; cursor_visible = 0;
        draw_cell(cursor_row, cursor_col);
        cursor_visible = saved;
    }
    if (c == '\n') {
        cursor_col = 0;
        cursor_row++;
        if (cursor_row >= rows) scroll();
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
    } else {
        if (cursor_row < rows && cursor_col < cols) {
            grid_char[cursor_row][cursor_col] = c;
            grid_attr[cursor_row][cursor_col] = attr;
        }
        cursor_col++;
        if (cursor_col >= cols) {
            cursor_col = 0;
            cursor_row++;
            if (cursor_row >= rows) scroll();
        }
    }
    if (cursor_row >= rows) cursor_row = rows - 1;
    if (cursor_col >= cols) cursor_col = cols - 1;
    draw_cell(cursor_row, cursor_col);
    flush();
}

void vga_puts(const char *s) {
    while (*s) vga_putc(*s++);
}

void vga_backspace(void) {
    vga_putc('\b');
}

void vga_tick(void) {
    if (!back) return;
    tick_counter++;
    if (tick_counter < 50000) return;
    tick_counter = 0;
    cursor_visible = !cursor_visible;
    draw_cell(cursor_row, cursor_col);
    flush();
}
