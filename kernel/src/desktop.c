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
int  desktop_get_theme(void){ return desktop_theme; }

static void draw_wallpaper(void) {
    for (int y=0;y<H;y++) {
        int t = y*255/H;
        uint32_t r,g,b;
        if (desktop_theme) { r = 225 + t/40; g = 230 + t/40; b = 240 + t/30; }
        else { r = 10 + t/8; g = 15 + t/10; b = 30 + t/6; }
        if (r>255) r=255;
        if (g>255) g=255;
        if (b>255) b=255;
        uint32_t c = (r<<16)|(g<<8)|b;
        for (int x=0;x<W;x++) vga_put_px(x,y,c);
    }
}

static void draw_menubar(void) {
    for (int y=0;y<MENUBAR_H;y++) {
        uint32_t c = T_MENUBAR();
        if (y < MENUBAR_H/2) c = T_MENUBAR2();
        for (int x=0;x<W;x++) vga_put_px(x,y,c);
    }
    vga_draw_text(8, 6, "CruxOS", T_ACCENT(), 2);
    const char *appname = "Desktop";
    if (focused_win>=0 && focused_win<nwin) appname = wins[focused_win].title;
    vga_draw_text(120, 8, appname, T_TEXT(), 1);
    uint64_t t = pit_ticks()/100;
    int sec = t%60; int min=(t/60)%60; int hr=(t/3600)%24;
    char buf[16]; 
    buf[0]='0'+hr/10; buf[1]='0'+hr%10; buf[2]=':';
    buf[3]='0'+min/10; buf[4]='0'+min%10; buf[5]=':';
    buf[6]='0'+sec/10; buf[7]='0'+sec%10; buf[8]=0;
    vga_draw_text(W-150, 8, buf, T_TEXT(), 1);
    vga_fill_rect(W-40, 8, 24, 10, T_TITLE());
    vga_fill_rect(W-38, 9, 18, 8, 0x22c55e);
    vga_fill_rect(W-16, 10, 3, 6, T_TITLE());
}

static void draw_dock(void) {
    int dock_w = 320; int dock_h = DOCK_H;
    int dx = (W-dock_w)/2; int dy = H - dock_h - 8;
    vga_fill_rect(dx+4, dy+4, dock_w, dock_h, T_SHADOW());
    vga_fill_rect(dx, dy, dock_w, dock_h, T_DOCK());
    for (int i=0;i<dock_w;i++){ vga_put_px(dx+i,dy,T_TITLE()); vga_put_px(dx+i,dy+dock_h-1,T_TITLE());}
    const char *labels[4] = {"T","A","C","F"};
    int ix = dx + 20;
    for (int i=0;i<4;i++) {
        int iy = dy + 10;
        int mx = mouse_x, my = mouse_y;
        int hover = (mx >= ix-4 && mx < ix+56+4 && my >= iy-4 && my < iy+56+4);
        int target = hover ? 56 : 48;
        if (dock_sz[i] < target) dock_sz[i] += 2;
        if (dock_sz[i] > target) dock_sz[i] -= 2;
        int sz = dock_sz[i];
        int off = (56 - sz)/2;
        vga_fill_rect(ix+off, iy+off, sz, sz, T_TITLE());
        uint32_t ic = (i==0)?0x2563eb:(i==1)?0x22c55e:(i==2)?0xf59e0b:0x8b5cf6;
        vga_fill_rect(ix+off+8, iy+off+8, sz-16, sz-16, ic);
        vga_draw_text(ix+off+sz/2-4, iy+off+sz/2-4, labels[i], 0xffffff, 1);
        ix += 70;
    }
}

static void draw_window(Window *wn) {
    if (!wn->visible || wn->minimized) return;
    draw_shadow(wn->x, wn->y, wn->w, wn->h);
    vga_fill_rect(wn->x, wn->y, wn->w, wn->h, T_WIN());
    uint32_t tc = wn->focused ? C_TITLEACT : C_TITLE;
    vga_fill_rect(wn->x, wn->y, wn->w, TITLE_H, tc);
    int bx = wn->x + 8;
    int by = wn->y + (TITLE_H-BTN)/2;
    vga_fill_rect(bx, by, BTN, BTN, 0xef4444);
    vga_fill_rect(bx+BTN+4, by, BTN, BTN, 0xfacc15);
    vga_fill_rect(bx+2*BTN+8, by, BTN, BTN, 0x16a34a);
    vga_draw_text(wn->x + 3*BTN + 16, wn->y + 6, wn->title, T_TEXT(), 1);
    /* resize grip */
    for (int i=0;i<10;i++){ vga_put_px(wn->x+wn->w-3-i, wn->y+wn->h-3, 0x94a3b8); vga_put_px(wn->x+wn->w-3, wn->y+wn->h-3-i, 0x94a3b8); }

    int cx = wn->x + 8; int cy = wn->y + TITLE_H + 8;
    if (wn->app == 0) {
        for (int r=0;r<TROWS;r++) {
            for (int c=0;c<TCOLS;c++) {
                char ch = term_grid[r][c];
                if (ch != ' ') vga_draw_char(cx + c*8, cy + r*10, ch, 0x22c55e, 1);
            }
        }
        vga_draw_char(cx + term_col*8, cy + term_row*10, '_', 0xffffff, 1);
    } else if (wn->app == 1) {
        vga_draw_text(cx, cy, "CruxOS v0.13.0", T_ACCENT(), 2);
        cy += 24;
        vga_draw_text(cx, cy, "Phase 9: visual desktop", T_TEXT(), 1); cy+=14;
        vga_draw_text(cx, cy, "Kernel: freestanding x86_64", T_TEXT(), 1); cy+=14;
        vga_draw_text(cx, cy, "Memory: PMM active", T_TEXT(), 1); cy+=14;
        vga_draw_text(cx, cy, "Telemetry: live", 0x22c55e, 1);
    } else if (wn->app == 2) {
        vga_draw_text(cx, cy, "Activity / Telemetry", T_ACCENT(), 1); cy+=16;
        uint64_t n = telemetry_count();
        uint64_t start = (n > 12) ? n-12 : 0;
        for (uint64_t i=start; i<n; i++) {
            const struct telemetry_event *e = telemetry_get(i);
            if (!e) continue;
            vga_draw_text(cx, cy, telemetry_type_name(e->type), 0xe5e7eb, 1);
            char pbuf[16]; int pi=0;
            uint32_t p = e->pid;
            if (p==0) pbuf[pi++]='0'; else { char tmp[16]; int ti=0; while(p){tmp[ti++]='0'+p%10; p/=10;} while(ti) pbuf[pi++]=tmp[--ti]; }
            pbuf[pi]=0;
            vga_draw_text(cx+120, cy, pbuf, 0x94a3b8, 1);
            cy += 12;
            if (cy > wn->y + wn->h - 10) break;
        }
    }
    if (wn->open_anim > 0) {
        uint8_t a = (uint8_t)(wn->open_anim * 16);
        vga_fill_rect_blend(wn->x, wn->y, wn->w, wn->h, 0x000000, a);
        wn->open_anim--;
    }
}

static void draw_cursor(void) {
    int mx = mouse_x, my = mouse_y;
    static const char *arrow[12] = {
        "X...........",
        "XX..........",
        "XXX.........",
        "XXXX........",
        "XXXXX.......",
        "XXXXXX......",
        "XXXXXXX.....",
        "XXXXXXXX....",
        "XXXXXXXXX...",
        "XXXX........",
        "XX.X........",
        "X..XX.......",
    };
    for (int y=0;y<12;y++)
        for (int x=0;x<12;x++) {
            if (arrow[y][x]=='X') vga_put_px(mx+x, my+y, 0xffffff);
        }
    for (int y=0;y<12;y++)
        for (int x=0;x<12;x++) {
            if (arrow[y][x]=='X') {
                if (x>0 && arrow[y][x-1]=='.') vga_put_px(mx+x-1,my+y,0x000000);
            }
        }
}

void desktop_render(void) {
    if (!desktop_on) return;
    draw_wallpaper();
    for (int i=0;i<nwin;i++) {
        if (i == focused_win) continue;
        draw_window(&wins[i]);
    }
    if (focused_win>=0 && focused_win<nwin) draw_window(&wins[focused_win]);
    draw_menubar();
    draw_dock();
    draw_cursor();
    vga_flush();
}

void desktop_tick(void) {
}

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
        int ddx=(W-dock_w)/2, ddy=H-dock_h-8;
        if (my >= ddy && my < ddy+dock_h) {
            int ix = ddx + 20;
            for (int i=0;i<4;i++) {
                int iy = ddy + 10;
                if (point_in(mx,my, ix-4, iy-4, 56, 56)) {
                    if (i==0) { if (nwin>0) { wins[0].visible=1; wins[0].minimized=0; focused_win=0; for(int j=0;j<nwin;j++) wins[j].focused=(j==0);} }
                    if (i==1) { if (nwin>1) { wins[1].visible=1; wins[1].minimized=0; focused_win=1; for(int j=0;j<nwin;j++) wins[j].focused=(j==1);} }
                    if (i==2) { if (nwin>2) { wins[2].visible=1; wins[2].minimized=0; focused_win=2; for(int j=0;j<nwin;j++) wins[j].focused=(j==2);} }
                    if (i==3) { if (nwin>0) { wins[0].visible=1; focused_win=0; } }
                    break;
                }
                ix += 70;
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
                if (point_in(mx,my,bx,by,BTN,BTN)) {
                    wins[hit].visible = 0;
                    wins[hit].minimized = 0;
                    if (focused_win==hit) { focused_win=-1; }
                    return;
                }
                if (point_in(mx,my,bx+BTN+4,by,BTN,BTN)) {
                    wins[hit].minimized = 1;
                    return;
                }
                if (point_in(mx,my,bx+2*BTN+8,by,BTN,BTN)) {
                    return;
                }
                wins[hit].dragging = 1;
                wins[hit].dox = mx - wins[hit].x;
                wins[hit].doy = my - wins[hit].y;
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
        if (c == '\r' || c == '\n') {
            term_putc('\n');
        } else if (c == '\b') {
            term_putc('\b');
        } else {
            term_putc((char)c);
        }
    }
}
