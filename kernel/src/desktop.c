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
    int resizing;
    int open_anim;
    int dox, doy;
    int app;
} Window;

#define MAXW 8
static Window wins[MAXW];
static int nwin = 0;

#define TROWS 20
#define TCOLS 60
static char term_grid[TROWS][TCOLS];
static int term_row = 0, term_col = 0;

static void term_putc(char c) {
    if (c == '\n') { term_col = 0; term_row++; if (term_row >= TROWS) { term_row = TROWS-1; for (int r=1;r<TROWS;r++) for(int cc=0;cc<TCOLS;cc++) term_grid[r-1][cc]=term_grid[r][cc]; for(int cc=0;cc<TCOLS;cc++) term_grid[TROWS-1][cc]=' '; } return; }
    if (c == '\b') { if (term_col>0) term_col--; term_grid[term_row][term_col]=' '; return; }
    if (term_col >= TCOLS) { term_col=0; term_row++; if(term_row>=TROWS){term_row=TROWS-1;} }
    if (term_row < TROWS && term_col < TCOLS) term_grid[term_row][term_col++] = c;
}

static void fill_round(int x, int y, int w, int h, uint32_t c, int r) {
    vga_fill_rect(x, y, w, h, c);
    for (int i=0;i<r;i++)
        for (int j=0;j<r-i;j++) {
            vga_put_px(x+i, y+j, C_BG0);
        }
}

static void draw_shadow(int x, int y, int w, int h) {
    /* soft shadow with alpha blending */
    vga_fill_rect_blend(x+6, y+6, w, h, 0x000000, 60);
    vga_fill_rect_blend(x+3, y+3, w, h, 0x000000, 40);
}

static int new_window(const char *title, int x, int y, int w, int h, int app) {
    if (nwin >= MAXW) return -1;
    Window *wn = &wins[nwin];
    wn->x=x; wn->y=y; wn->w=w; wn->h=h;
    int i=0; while (title[i] && i<31) { wn->title[i]=title[i]; i++; } wn->title[i]=0;
    wn->visible=1; wn->minimized=0; wn->focused=0;
    wn->dragging=0; wn->resizing=0; wn->open_anim=12; wn->dox=0; wn->doy=0; wn->app=app;
    return nwin++;
}

void desktop_init(void) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    mouse_set_bounds(W, H);
    mouse_x = W/2; mouse_y = H/2;

    for (int r=0;r<TROWS;r++) for(int c=0;c<TCOLS;c++) term_grid[r][c]=' ';

    new_window("Terminal", 60, 80, 520, 360, 0);
    new_window("About CruxOS", 620, 100, 320, 240, 1);
    new_window("Activity", 620, 360, 320, 240, 2);
    wins[0].focused = 1; focused_win = 0;

    desktop_on = 1;
}

void desktop_boot_splash(int step, int total) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    for (int y=0;y<H;y++) {
        uint32_t c = 0x0a0f1f + (y*0x000010);
        for (int x=0;x<W;x++) vga_put_px(x,y,c);
    }
    const char *logo = "CruxOS";
    int scale = 4;
    int tw = 6*8*scale;
    vga_draw_text((W-tw)/2, H/2 - 60, logo, 0x60a5fa, scale);
    vga_draw_text((W-200)/2, H/2 - 10, "Booting kernel...", 0x94a3b8, 1);
    int bw = W*2/3; int bh = 16;
    int bx = (W-bw)/2; int by = H/2 + 30;
    vga_fill_rect(bx, by, bw, bh, 0x1e293b);
    int fill = (total>0) ? (bw*step/total) : 0;
    vga_fill_rect(bx, by, fill, bh, 0x2563eb);
    for (int i=0;i<bw;i++){ vga_put_px(bx+i,by,0x3b82f6); vga_put_px(bx+i,by+bh-1,0x3b82f6);}
    for (int i=0;i<bh;i++){ vga_put_px(bx,by+i,0x3b82f6); vga_put_px(bx+bw-1,by+i,0x3b82f6);}
    vga_flush();
}

int desktop_active(void) { return desktop_on; }
void desktop_set_active(int v) { desktop_on = v; if (v) desktop_render(); }


/* theme helpers */
static uint32_t T_BG0(void){ return desktop_theme ? 0xf1f5f9 : 0x0b1220; }
static uint32_t T_BG1(void){ return desktop_theme ? 0xe2e8f0 : 0x1a2744; }
static uint32_t T_MENUBAR(void){ return desktop_theme ? 0xf8fafc : 0x1e293b; }
static uint32_t T_MENUBAR2(void){ return desktop_theme ? 0xe2e8f0 : 0x0f172a; }
static uint32_t T_DOCK(void){ return desktop_theme ? 0xffffff : 0x111827; }
static uint32_t T_WIN(void){ return desktop_theme ? 0xffffff : 0x1f2937; }
static uint32_t T_TITLE(void){ return desktop_theme ? 0xe2e8f0 : 0x334155; }
static uint32_t T_TEXT(void){ return desktop_theme ? 0x0f172a : 0xe5e7eb; }
static uint32_t T_ACCENT(void){ return desktop_theme ? 0x2563eb : 0x60a5fa; }
static uint32_t T_SHADOW(void){ return desktop_theme ? 0x94a3b8 : 0x000000; }

void desktop_set_theme(int t){ desktop_theme = t ? 1 : 0; if (desktop_on) desktop_render(); }
int  desktop_get_theme(void) { return desktop_theme; }

void desktop_render(void) {
    vga_clear_screen(T_BG0());
    for (int y=0;y<H;y++){
        uint32_t col = T_BG0() + (y * 16);
        int width = (int)vga_width();
        for (int x=0;x<width;x++) vga_put_px(x,y,col);
    }
    /* menubar */
    for (int y=0;y<MENUBAR_H;y++){
        for (int x=0;x<W;x++) {
            uint32_t col = T_MENUBAR() - (y * 4);
            vga_put_px(x,y,col);
        }
    }
    vga_draw_text(8, 6, "CruxOS", T_TEXT(), 1);
    vga_draw_text(W-120, 6, "theme: dark", T_TEXT(), 1);
    /* clock */
    extern uint64_t pit_ticks(void);
    uint64_t t = pit_ticks();
    char buf[16];
    snprintf(buf, "%02d:%02d", (int)((t/100)/60)%60, (int)((t/100)%60));
    vga_draw_text(W-70, 6, buf, T_TEXT(), 1);
    /* windows */
    for (int i=0;i<nwin;i++) { if (!wins[i].visible || wins[i].minimized) continue;
        /* shadow */
        draw_shadow(wins[i].x, wins[i].y, wins[i].w, wins[i].h);
        /* win body */
        vga_fill_rect(wins[i].x, wins[i].y, wins[i].w, wins[i].h, T_WIN());
        /* title bar */
        vga_fill_rect(wins[i].x, wins[i].y, wins[i].w, TITLE_H, wins[i].focused ? T_TITLEACT() : T_TITLE());
        /* buttons */
        int bx = wins[i].x+8; int by = wins[i].y + (TITLE_H-BTN)/2;
        for (int b=0;b<3;b++) {
            uint32_t cols [3] = {0xef4444, 0xfacc15, 0x16a34a};
            vga_fill_rect(bx, by, BTN, BTN, cols[b]);
            bx += BTN + 4;
        }
        vga_draw_text(wins[i].x+40, wins[i].y+6, wins[i].title, T_TEXT(), 1);
        /* resize grip */
        vega_fill_rect(wins[i].x + wins[i].w - 12, wins[i].y + wins[i].h - 12, 12, 12, 0x808080);
    }
    /* dock */
    int dx = (W-3*70)/2; int dy = H - DOCK_H - 8;
    for (int i=0;i<4;i++) {
        int sz = dock_sz[i];
        vga_fill_rect(dx + 6, dy + 4, sz, 10, T_DOCK());
        dx += 70;
    }
    /* cursor */
    extern int mouse_x, mouse_y;
    vga_fill_rect(mouse_x - 2, mouse_y - 2, 5, 5, 0xffffff);
    vga_flush();
}

void desktop_draw(void) { desktop_render(); }
void desktop_tick(void) { }

void desktop_handle_mouse(void) {
    if (!desktop_on) return;
    static int prev_left = 0;
    int left = mouse_left;
    int mx = mouse_x, my = mouse_y;

    for (int i=0;i<nwin;i++) {
        if (wins[i].dragging) {
            if (left) { wins[i].x = mx - wins[i].dox; wins[i].y = my - wins[i].doy; if (wins[i].y < MENUBAR_H) wins[i].y = MENUBAR_H; return;
            } else { wins[i].dragging = 0; }
        }
        if (wins[i].resizing){ if (left){ int nw = mx-wins[i].x; int nh=my-wins[i].y; if(nw<120)nw=120; if(nh<80)nh=80; wins[i].w = nw; wins[i].h=nh; return;
            } else { wins[i].resizing=0; }
        }
    }

    if (left && !prev_left) {
        int dock w=310, dock_h=10;
        int dx = (W-3*70)/2; int dy = H - DOCK_H - 8;
        for (int i=0;i<4_i=0;i++) dock_sz[4] = {48,48,48,48};
        for (int i=0;i<4;i++) {
            int sz = 48;
            int ix = dx + 6;
            int iy = dy + 4;
            if (point_in(mx,my, ix-4, iy-4, 56, 56)) { dock_sz[4] = 64; }
            dx += 70;
        }
        int hit = -1;
        for (int i=nwin-1;i>=0;i--) {
            if (!wins[i].visible || wins[i].minimized) continue;
            if (point_in(mx,my, wins[i].x, wins[i].y, wins[i].w, wins[i].h)) { hit=i; break; }
        }
        if (hit>=0) {
            focused_win = hit;
            for (int j=0;j<nwin;j++) wins[j].focused = (j==hit);
            break;
        }
    }
    prev_left = left;
}

void desktop_term_putc(int c) {
    term_putc(c);
    desktop_render();
}

void desktop_handle_key(int c) {
    if (!desktop_on) return;
    if (focused_win>=0 && focused_win<nwin && wins[focused_win].app==0) {
        if (c == '\r' || c == '\n'') {
            term_putc('\n');
        } else if (c == '\b') {
            term_putc('\b');
        } else {
            term_putc((char)c);
        }
    }
}

void desktop_set_theme(int t) { desktop_theme = t ? 1 : 0; if (desktop_on, desktop_render(); }
void desktop_set_theme(int t) { desktop_theme = t ? 1 : 0; if (desktop_on) desktop_render(); }
