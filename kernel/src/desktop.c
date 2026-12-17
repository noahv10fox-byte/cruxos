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
#define MAXW 8
#define TROWS 20
#define TCOLS 60

static int W, H;
static int desktop_on = 0;
static int desktop_theme = 0; /* 0 dark, 1 light */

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

static Window wins[MAXW];
static int nwin = 0;
static char term_grid[TROWS][TCOLS];
static int term_row = 0, term_col = 0;

static uint32_t T_MENUBAR(void){ return desktop_theme ? 0xf8fafc : 0x1e293b; }
static uint32_t T_DOCK(void){ return desktop_theme ? 0xf1f5f9 : 0x111827; }
static uint32_t T_WIN(void){ return desktop_theme ? 0xffffff : 0x1f2937; }
static uint32_t T_TITLE(void){ return desktop_theme ? 0xe2e8f0 : 0x334155; }
static uint32_t T_TITLEACT(void){ return desktop_theme ? 0x3b82f6 : 0x2563eb; }
static uint32_t T_TEXT(void){ return desktop_theme ? 0x0f172a : 0xe5e7eb; }
static uint32_t T_ACCENT(void){ return desktop_theme ? 0x2563eb : 0x60a5fa; }

static void term_putc(char c) {
    if (c == '\n') { term_col = 0; term_row++; if (term_row >= TROWS) { term_row = TROWS-1; for (int r=1;r<TROWS;r++) for(int cc=0;cc<TCOLS;cc++) term_grid[r-1][cc]=term_grid[r][cc]; for(int cc=0;cc<TCOLS;cc++) term_grid[TROWS-1][cc]=' '; } return; }
    if (c == '\b') { if (term_col>0) term_col--; term_grid[term_row][term_col]=' '; return; }
    if (term_col >= TCOLS) { term_col=0; term_row++; if(term_row>=TROWS){term_row=TROWS-1;} }
    if (term_row < TROWS && term_col < TCOLS) term_grid[term_row][term_col++] = c;
}

static void draw_shadow(int x, int y, int w, int h) {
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
    if (W==0) W=1024;
    if (H==0) H=768;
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
    if (W==0) W=1024;
    if (H==0) H=768;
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

void desktop_render(void) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024;
    if (H==0) H=768;
    for (int y=0;y<H;y++){
        uint32_t col = desktop_theme ? (0xf1f5f9 - (y/20)*0x000101) : (0x0b1220 + (y*0x000010));
        for (int x=0;x<W;x++) vga_put_px(x,y,col);
    }
    /* menubar */
    for (int y=0;y<MENUBAR_H;y++) for (int x=0;x<W;x++) vga_put_px(x,y, T_MENUBAR() - (uint32_t)(desktop_theme?0: y*2));
    vga_draw_text(8, 6, "CruxOS", T_TEXT(), 1);
    extern uint64_t pit_ticks(void);
    uint64_t t = pit_ticks();
    char tbuf[16];
    uint32_t sec = (uint32_t)(t/100);
    uint32_t mmn = (sec/60)%60; uint32_t ss = sec%60;
    tbuf[0] = '0'+(mmn/10); tbuf[1]='0'+(mmn%10); tbuf[2]=':'; tbuf[3]='0'+(ss/10); tbuf[4]='0'+(ss%10); tbuf[5]=0;
    vga_draw_text(W-60, 6, tbuf, T_TEXT(), 1);
    /* windows */
    for (int i=0;i<nwin;i++) {
        if (!wins[i].visible || wins[i].minimized) continue;
        int anim = wins[i].open_anim;
        int ox = (anim>0)?(anim*2):0; int oy=(anim>0)?(anim*2):0;
        int wx=wins[i].x+ox, wy=wins[i].y+oy, ww=wins[i].w-ox*2, wh=wins[i].h-oy*2;
        if (ww<40) {ww=wins[i].w; wx=wins[i].x;} if (wh<30){wh=wins[i].h; wy=wins[i].y;}
        if (wins[i].open_anim>0) wins[i].open_anim--;
        draw_shadow(wx,wy,ww,wh);
        vga_fill_rect(wx, wy, ww, wh, T_WIN());
        uint32_t tcol = wins[i].focused ? T_TITLEACT() : T_TITLE();
        vga_fill_rect(wx, wy, ww, TITLE_H, tcol);
        int bx = wx+8; int by = wy + (TITLE_H-BTN)/2;
        vga_fill_rect(bx, by, BTN, BTN, 0xef4444);
        vga_fill_rect(bx+BTN+4, by, BTN, BTN, 0xfacc15);
        vga_fill_rect(bx+2*BTN+8, by, BTN, BTN, 0x16a34a);
        vga_draw_text(wx+60, wy+6, wins[i].title, T_TEXT(), 1);
        for (int gy=0; gy<10; gy++) for (int gx=0; gx<10; gx++) if (gx+gy>8) vga_put_px(wx+ww-10+gx, wy+wh-10+gy, 0x808080);
        if (wins[i].app == 0) {
            int tx = wx+8, ty = wy+TITLE_H+8;
            for (int r=0;r<TROWS && ty + r*10 < wy+wh-8;r++) {
                for (int c=0;c<TCOLS && tx + c*8 < wx+ww-8;c++) {
                    char s[2]; s[0]=term_grid[r][c]; s[1]=0;
                    if (s[0] && s[0] != ' ') vga_draw_text(tx+c*8, ty+r*10, s, T_TEXT(), 1);
                }
            }
        } else if (wins[i].app == 1) {
            vga_draw_text(wx+12, wy+TITLE_H+16, "CruxOS v0.13.0", T_TEXT(), 1);
            vga_draw_text(wx+12, wy+TITLE_H+36, "Freestanding x86_64 kernel", T_ACCENT(), 1);
            vga_draw_text(wx+12, wy+TITLE_H+56, "Themes: light / dark", T_TEXT(), 1);
        } else {
            vga_draw_text(wx+12, wy+TITLE_H+16, "Tasks: active", T_TEXT(), 1);
            vga_draw_text(wx+12, wy+TITLE_H+36, "PIT: 100 Hz", T_ACCENT(), 1);
        }
    }
    /* dock */
    int dock_w = 4*70;
    int ddx = (W-dock_w)/2; int ddy = H - DOCK_H - 8;
    vga_fill_rect_blend(ddx, ddy, dock_w, DOCK_H, T_DOCK(), 200);
    for (int i=0;i<4;i++) {
        int sz = dock_sz[i];
        int cx = ddx + i*70 + 35;
        int cy = ddy + DOCK_H/2;
        int dxm = mouse_x - cx; if (dxm<0) dxm=-dxm;
        int dym = mouse_y - cy; if (dym<0) dym=-dym;
        int target = 48;
        if (dxm < 60 && dym < 50) target = 64 - dxm/4;
        if (target < 48) target = 48;
        if (dock_sz[i] < target) dock_sz[i]+=2;
        else if (dock_sz[i] > target) dock_sz[i]-=2;
        sz = dock_sz[i];
        int ix = ddx + i*70 + (70-sz)/2;
        int iy = ddy + (DOCK_H-sz)/2;
        uint32_t icols[4] = {0x2563eb, 0x16a34a, 0xf59e0b, 0x8b5cf6};
        vga_fill_rect(ix, iy, sz, sz-8, icols[i]);
    }
    /* cursor */
    vga_fill_rect(mouse_x-1, mouse_y-1, 3, 12, 0xffffff);
    vga_fill_rect(mouse_x-1, mouse_y-1, 8, 3, 0xffffff);
    vga_flush();
}

void desktop_draw(void) { desktop_render(); }
void desktop_tick(void) { }

static int point_in(int x,int y,int rx,int ry,int rw,int rh){ return x>=rx && y>=ry && x<rx+rw && y<ry+rh; }

void desktop_handle_mouse(void) {
    if (!desktop_on) return;
    static int prev_left = 0;
    int left = mouse_left;
    int mx = mouse_x, my = mouse_y;

    for (int i=0;i<nwin;i++) {
        if (wins[i].dragging) {
            if (left) { wins[i].x = mx - wins[i].dox; wins[i].y = my - wins[i].doy; if (wins[i].y < MENUBAR_H) wins[i].y = MENUBAR_H; return; }
            else { wins[i].dragging = 0; }
        }
        if (wins[i].resizing) {
            if (left) { int nw = mx - wins[i].x; int nh = my - wins[i].y; if (nw < 120) nw = 120; if (nh < 80) nh = 80; wins[i].w = nw; wins[i].h = nh; return; }
            else { wins[i].resizing = 0; }
        }
    }

    if (left && !prev_left) {
        int dock_w = 4*70;
        int ddx = (W-dock_w)/2; int ddy = H - DOCK_H - 8;
        for (int i=0;i<4;i++) {
            int ix = ddx + i*70 + 6; int iy = ddy + 4;
            if (point_in(mx,my, ix-4, iy-4, 64, 64)) {
                if (i==0 && nwin>0) { wins[0].visible=1; wins[0].minimized=0; focused_win=0; for(int j=0;j<nwin;j++) wins[j].focused=(j==0); }
                if (i==1 && nwin>1) { wins[1].visible=1; wins[1].minimized=0; focused_win=1; for(int j=0;j<nwin;j++) wins[j].focused=(j==1); }
                if (i==2 && nwin>2) { wins[2].visible=1; wins[2].minimized=0; focused_win=2; for(int j=0;j<nwin;j++) wins[j].focused=(j==2); }
                if (i==3 && nwin>0) { wins[0].visible=1; wins[0].minimized=0; focused_win=0; for(int j=0;j<nwin;j++) wins[j].focused=(j==0); }
                prev_left = left; return;
            }
        }
        int hit = -1;
        for (int i=nwin-1;i>=0;i--) {
            if (!wins[i].visible || wins[i].minimized) continue;
            if (point_in(mx,my, wins[i].x, wins[i].y, wins[i].w, wins[i].h)) { hit=i; break; }
        }
        if (hit>=0) {
            focused_win = hit;
            for (int j=0;j<nwin;j++) wins[j].focused = (j==hit);
            int bx = wins[hit].x + 8;
            int by = wins[hit].y + (TITLE_H-BTN)/2;
            if (my < wins[hit].y + TITLE_H) {
                if (point_in(mx,my,bx,by,BTN,BTN)) { wins[hit].visible = 0; wins[hit].minimized = 0; if (focused_win==hit) focused_win=-1; prev_left=left; return; }
                if (point_in(mx,my,bx+BTN+4,by,BTN,BTN)) { wins[hit].minimized = 1; prev_left=left; return; }
                if (point_in(mx,my,bx+2*BTN+8,by,BTN,BTN)) { prev_left=left; return; }
                wins[hit].dragging = 1; wins[hit].dox = mx - wins[hit].x; wins[hit].doy = my - wins[hit].y;
            } else if (mx >= wins[hit].x + wins[hit].w - 12 && my >= wins[hit].y + wins[hit].h - 12) {
                wins[hit].resizing = 1;
            }
        }
    }
    prev_left = left;
}

void desktop_term_putc(char c) { term_putc(c); }

void desktop_handle_key(int c) {
    if (!desktop_on) return;
    if (focused_win>=0 && focused_win<nwin && wins[focused_win].app==0) {
        if (c == '\r' || c == '\n') term_putc('\n');
        else if (c == '\b') term_putc('\b');
        else term_putc((char)c);
    }
}

int desktop_get_theme(void) { return desktop_theme; }
void desktop_set_theme(int t) { desktop_theme = t ? 1 : 0; if (desktop_on) desktop_render(); }
