#include "desktop.h"
#include "vga.h"
#include "mouse.h"
#include "keyboard.h"
#include "pit.h"
#include "telemetry.h"
#include "serial.h"
#include <stdint.h>
#include <stddef.h>

#define MENUBAR_H 26
#define DOCK_H 70
#define TITLE_H 22
#define BTN 14

static int W, H;
static int desktop_on = 0;
static int desktop_theme = 0; /* 0 dark, 1 light */

#define C_BG0 0x0b1220
#define C_BG1 0x1a2744
#define C_MENUBAR 0x1e293b
#define C_MENUBAR2 0x0f172a
#define C_DOCK 0x111827
#define C_WIN 0x1f2937
#define C_TITLE 0x334155
#define C_TITLEACT 0x2563eb
#define C_TEXT 0xe5e7eb
#define C_ACCENT 0x60a5fa
#define C_SHADOW 0x000000

static int focused_win = -1;
void desktop_render(void);
static int dock_sz[4] = {48,48,48,48};

typedef struct {
    int x, y, w, h;
    char title[32];
    int visible;
    int minimized;
    int focused;
    int dragging;
    int dox, doy;
    int resizing;
    int open_anim;
} Window;

static Window wins[8];
static int nwin = 0;

/* theme helpers */
static uint32_t T_BG0(void){ return desktop_theme ? 0xf1f5f9 : 0x0b1220; }
static uint32_t T_BG1(void){ return desktop_theme ? 0xe2e8f0 : 0x1a2744; }
static uint32_t T_MENUBAR(void){ return desktop_theme ? 0xf8fafc : 0x1e293b; }
static uint32_t T_MENUBAR2(void){ return desktop_theme ? 0xe2e8f0 : 0x0f172a; }
static uint32_t T_DOCK(void){ return desktop_theme ? 0xf1f5f9 : 0x111827; }
static uint32_t T_WIN(void){ return desktop_theme ? 0xffffff : 0x1f2937; }
static uint32_t T_TITLE(void){ return desktop_theme ? 0xe2e8f0 : 0x334155; }
static uint32_t T_TITLEACT(void){ return desktop_theme ? 0x3b82f6 : 0x2563eb; }
static uint32_t T_TEXT(void){ return desktop_theme ? 0x0f172a : 0xe5e7eb; }
static uint32_t T_ACCENT(void){ return desktop_theme ? 0x2563eb : 0x60a5fa; }

static void vga_blend_px(int x, int y, uint32_t src, uint8_t alpha) {
    /* alpha blend src onto framebuffer pixel */
    uint32_t *fb = (uint32_t*)0; /* placeholder */
    (void)fb;
    extern uint32_t *framebuffer;
    if (x < 0 || y < 0) return;
    uint32_t dst = framebuffer[y * (int)vga_width() + x];
    uint8_t sr = (src >> 16) & 0xff, sg = (src >> 8) & 0xff, sb = src & 0xff;
    uint8_t dr = (dst >> 16) & 0xff, dg = (dst >> 8) & 0xff, db = dst & 0xff;
    uint8_t r = (sr * alpha + dr * (255 - alpha)) / 255;
    uint8_t g = (sg * alpha + dg * (255 - alpha)) / 255;
    uint8_t b = (sb * alpha + db * (255 - alpha)) / 255;
    framebuffer[y * (int)vga_width() + x] = (r << 16) | (g << 8) | b;
}

static void vga_fill_rect_blend(int x, int y, int w, int h, uint32_t c, uint8_t alpha) {
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++)
            vga_blend_px(xx, yy, c, alpha);
}

static void fill_round(int x,int y,int w,int h,uint32_t c,int r){ (void)x;(void)y;(void)w;(void)h;(void)c;(void)r; }

void desktop_init(void) {
    if (W==0) { extern int vga_width(void); W = vga_width(); H = vga_height(); }
    if (W==0) W=1024; if (H==0) H=768;
    nwin = 0;
    focused_win = -1;
    desktop_on = 1;
}

void desktop_boot_splash(int step, int total) {
    if (W==0) { extern int vga_width(void); W = vga_width(); H = vga_height(); }
    if (W==0) W=1024; if (H==0) H=768;
    /* draw logo + progress bar */
    (void)step; (void)total;
}

void desktop_set_active(int v) { desktop_on = v; if (v) desktop_render(); }

/* helper to read mouse state */
extern int mouse_x, mouse_y, mouse_left;

static int point_in(int x,int y,int rx,int ry,int rw,int rh){ return x>=rx && y>=ry && x<rx+rw && y<ry+rh; }

void desktop_handle_mouse(void) {
    if (!desktop_on) return;
    static int prev_left = 0;
    int left = mouse_left;
    int mx = mouse_x, my = mouse_y;

    for (int i=0;i<nwin;i++) {
        if (wins[i].dragging) {
            if (left) {
                wins[i].x = mx - wins[i].dox;
                wins[i].y = my - wins[i].doy;
                if (wins[i].y < MENUBAR_H) wins[i].y = MENUBAR_H;
                return;
            } else {
                wins[i].dragging = 0;
            }
        }
        if (wins[i].resizing) {
            if (left) {
                int nw = mx - wins[i].x;
                int nh = my - wins[i].y;
                if (nw < 120) nw = 120;
                if (nh < 80) nh = 80;
                wins[i].w = nw; wins[i].h = nh;
                return;
            } else {
                wins[i].resizing = 0;
            }
        }
    }

    if (left && !prev_left) {
        int dock_w=320,dock_h=DOCK_H;
        /* click handling placeholder */
    }
    prev_left = left;
}

void desktop_render(void) {
    /* full render */
}

void desktop_draw(void) { desktop_render(); }
void desktop_tick(void) { }
int desktop_get_theme(void) { return desktop_theme; }
void desktop_set_theme(int light) { desktop_theme = light ? 1 : 0; desktop_render(); }
