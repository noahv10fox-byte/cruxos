#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdnoreturn.h>

#include "limine.h"

__attribute__((used, section(".limine_requests")))
static volatile uint64_t limine_base_revision[] = LIMINE_BASE_REVISION(6);

__attribute__((used, section(".limine_requests")))
static volatile struct limine_framebuffer_request framebuffer_request = {
    .id = LIMINE_FRAMEBUFFER_REQUEST_ID,
    .revision = 0
};

__attribute__((used, section(".limine_requests_start")))
static volatile uint64_t limine_requests_start_marker[] = LIMINE_REQUESTS_START_MARKER;

__attribute__((used, section(".limine_requests_end")))
static volatile uint64_t limine_requests_end_marker[] = LIMINE_REQUESTS_END_MARKER;

static void hcf(void) {
    for (;;) __asm__ volatile ("hlt");
}

static const uint8_t font_C[8] = { 0x38, 0x60, 0xC0, 0xC0, 0xC0, 0x60, 0x38, 0x00 };
static const uint8_t font_r[8] = { 0x00, 0x00, 0x70, 0x60, 0x40, 0x40, 0x40, 0x00 };
static const uint8_t font_u[8] = { 0x00, 0x00, 0x88, 0x88, 0x88, 0x88, 0x78, 0x00 };
static const uint8_t font_x[8] = { 0x00, 0x00, 0x88, 0x50, 0x20, 0x50, 0x88, 0x00 };
static const uint8_t font_O[8] = { 0x38, 0x44, 0x82, 0x82, 0x82, 0x44, 0x38, 0x00 };
static const uint8_t font_S[8] = { 0x3C, 0x60, 0x60, 0x30, 0x0C, 0x0C, 0x78, 0x00 };
static const uint8_t font_space[8] = { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };

static const uint8_t *glyph_for(char c) {
    switch (c) {
        case 'C': return font_C;
        case 'r': return font_r;
        case 'u': return font_u;
        case 'x': return font_x;
        case 'O': return font_O;
        case 'S': return font_S;
        default:  return font_space;
    }
}

static void put_pixel(struct limine_framebuffer *fb, int x, int y, uint32_t color) {
    if (x < 0 || y < 0) return;
    if ((size_t)x >= fb->width || (size_t)y >= fb->height) return;
    uint32_t *p = (uint32_t *)((char *)fb->address + (size_t)y * fb->pitch + (size_t)x * 4);
    *p = color;
}

static void draw_glyph(struct limine_framebuffer *fb, const uint8_t *g, int ox, int oy, int scale, uint32_t color) {
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            if (g[row] & (1 << (7 - col))) {
                for (int sy = 0; sy < scale; sy++)
                    for (int sx = 0; sx < scale; sx++)
                        put_pixel(fb, ox + col * scale + sx, oy + row * scale + sy, color);
            }
        }
    }
}

void kmain(void) {
    if (LIMINE_BASE_REVISION_SUPPORTED(limine_base_revision) == false) hcf();
    if (framebuffer_request.response == NULL || framebuffer_request.response->framebuffer_count < 1) hcf();

    struct limine_framebuffer *fb = framebuffer_request.response->framebuffers[0];
    if (fb->memory_model != LIMINE_FRAMEBUFFER_RGB || fb->bpp != 32) hcf();

    const uint32_t bg = 0x000B1220;
    const uint32_t fg = 0x00E8F0FF;

    for (size_t y = 0; y < fb->height; y++)
        for (size_t x = 0; x < fb->width; x++)
            put_pixel(fb, (int)x, (int)y, bg);

    const char *str = "CruxOS";
    const int scale = 8;
    const int charw = 8 * scale;
    const int gap = 2 * scale;
    size_t len = 0;
    while (str[len] != '\0') len++;

    int totalw = (int)len * charw + (int)(len > 0 ? len - 1 : 0) * gap;
    int totalh = 8 * scale;

    int x0 = ((int)fb->width - totalw) / 2;
    int y0 = ((int)fb->height - totalh) / 2;

    for (size_t i = 0; i < len; i++)
        draw_glyph(fb, glyph_for(str[i]), x0 + (int)i * (charw + gap), y0, scale, fg);

    int cx = x0 + totalw + 2 * scale;
    int cy = y0;
    for (;;) {
        for (int yy = 0; yy < 8 * scale; yy++)
            for (int xx = 0; xx < scale; xx++)
                put_pixel(fb, cx + xx, cy + yy, fg);
        for (volatile uint64_t d = 0; d < 15000000ULL; d++) { }
        for (int yy = 0; yy < 8 * scale; yy++)
            for (int xx = 0; xx < scale; xx++)
                put_pixel(fb, cx + xx, cy + yy, bg);
        for (volatile uint64_t d = 0; d < 15000000ULL; d++) { }
    }
}