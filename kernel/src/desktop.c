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

/* colors */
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

typedef struct {
    int x, y, w, h;
    char title[32];
    int visible;
    int minimized;
    int focused;
    int dragging;
    int dox, doy;
    int app; /* 0 terminal,1 about,2 activity */
} Window;

#define MAXW 8
static Window wins[MAXW];
static int nwin = 0;

/* terminal text buffer (simple) */
#define TROWS 20
#define TCOLS 60
static char term_grid[TROWS][TCOLS];
static int term_row = 0, term_col = 0;

static void term_putc(char c) {
    if (c == '\n') { term_col = 0; term_row++; if (term_row >= TROWS) { term_row = TROWS-1; /* scroll */ for (int r=1;r<TROWS;r++) for(int cc=0;cc<TCOLS;cc++) term_grid[r-1][cc]=term_grid[r][cc]; for(int cc=0;cc<TCOLS;cc++) term_grid[TROWS-1][cc]=' '; } return; }
    if (c == '\b') { if (term_col>0) term_col--; term_grid[term_row][term_col]=' '; return; }
    if (term_col >= TCOLS) { term_col=0; term_row++; if(term_row>=TROWS){term_row=TROWS-1;} }
    if (term_row < TROWS && term_col < TCOLS) term_grid[term_row][term_col++] = c;
}

static void term_puts(const char *s){ while(*s) term_putc(*s++); }

static void fill_round(int x, int y, int w, int h, uint32_t c, int r) {
    /* simple: fill rect plus corner cutouts */
    vga_fill_rect(x, y, w, h, c);
    /* cut corners by painting bg? We'll just leave square for simplicity; approximate rounded via corner triangles */
    for (int i=0;i<r;i++)
        for (int j=0;j<r-i;j++) {
            /* top-left */
            vga_put_px(x+i, y+j, C_BG0); /* not ideal but ok */
        }
    /* skip complex rounding to keep robust; use square rects */
}

static void draw_shadow(int x, int y, int w, int h) {
    /* cheap shadow: offset dark rect */
    vga_fill_rect(x+4, y+4, w, h, 0x000000);
}

static int new_window(const char *title, int x, int y, int w, int h, int app) {
    if (nwin >= MAXW) return -1;
    Window *wn = &wins[nwin];
    wn->x=x; wn->y=y; wn->w=w; wn->h=h;
    int i=0; while (title[i] && i<31) { wn->title[i]=title[i]; i++; } wn->title[i]=0;
    wn->visible=1; wn->minimized=0; wn->focused=0;
    wn->dragging=0; wn->dox=0; wn->doy=0; wn->app=app;
    return nwin++;
}

void desktop_init(void) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    mouse_set_bounds(W, H);
    mouse_x = W/2; mouse_y = H/2;

    /* term grid init */
    for (int r=0;r<TROWS;r++) for(int c=0;c<TCOLS;c++) term_grid[r][c]=' ';

    /* windows */
    new_window("Terminal", 60, 80, 520, 360, 0);
    new_window("About CruxOS", 620, 100, 320, 240, 1);
    new_window("Activity", 620, 360, 320, 240, 2);
    wins[0].focused = 1; focused_win = 0;

    desktop_on = 1;
}

/* boot splash */
void desktop_boot_splash(int step, int total) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    /* background gradient */
    for (int y=0;y<H;y++) {
        uint32_t c = 0x0a0f1f + (y*0x000010);
        for (int x=0;x<W;x++) vga_put_px(x,y,c);
    }
    /* logo text */
    const char *logo = "CruxOS";
    int scale = 4;
    int tw = 6*8*scale;
    vga_draw_text((W-tw)/2, H/2 - 60, logo, 0x60a5fa, scale);
    vga_draw_text((W-200)/2, H/2 - 10, "Booting kernel...", 0x94a3b8, 1);
    /* progress bar */
    int bw = W*2/3; int bh = 16;
    int bx = (W-bw)/2; int by = H/2 + 30;
    vga_fill_rect(bx, by, bw, bh, 0x1e293b);
    int fill = (total>0) ? (bw*step/total) : 0;
    vga_fill_rect(bx, by, fill, bh, 0x2563eb);
    /* border */
    for (int i=0;i<bw;i++){ vga_put_px(bx+i,by,0x3b82f6); vga_put_px(bx+i,by+bh-1,0x3b82f6);}
    for (int i=0;i<bh;i++){ vga_put_px(bx,by+i,0x3b82f6); vga_put_px(bx+bw-1,by+i,0x3b82f6);}
    vga_flush();
}

int desktop_active(void) { return desktop_on; }
void desktop_set_active(int v) { desktop_on = v; }

static void draw_wallpaper(void) {
    for (int y=0;y<H;y++) {
        /* dark elegant gradient */
        int t = y*255/H;
        uint32_t r = 10 + t/8;
        uint32_t g = 15 + t/10;
        uint32_t b = 30 + t/6;
        uint32_t c = (r<<16)|(g<<8)|b;
        for (int x=0;x<W;x++) vga_put_px(x,y,c);
    }
}

static void draw_menubar(void) {
    /* gradient bar */
    for (int y=0;y<MENUBAR_H;y++) {
        uint32_t c = 0x1e293b;
        if (y < MENUBAR_H/2) c = 0x334155;
        for (int x=0;x<W;x++) vga_put_px(x,y,c);
    }
    /* logo */
    vga_draw_text(8, 6, "CruxOS", 0x60a5fa, 2);
    /* active app name */
    const char *appname = "Desktop";
    if (focused_win>=0 && focused_win<nwin) appname = wins[focused_win].title;
    vga_draw_text(120, 8, appname, 0xe5e7eb, 1);
    /* right: time */
    uint64_t t = pit_ticks()/100;
    int sec = t%60; int min=(t/60)%60; int hr=(t/3600)%24;
    char buf[16]; 
    buf[0]='0'+hr/10; buf[1]='0'+hr%10; buf[2]=':';
    buf[3]='0'+min/10; buf[4]='0'+min%10; buf[5]=':';
    buf[6]='0'+sec/10; buf[7]='0'+sec%10; buf[8]=0;
    vga_draw_text(W-150, 8, buf, 0xe5e7eb, 1);
    /* battery symbol */
    vga_fill_rect(W-40, 8, 24, 10, 0x334155);
    vga_fill_rect(W-38, 9, 18, 8, 0x22c55e);
    vga_fill_rect(W-16, 10, 3, 6, 0x334155);
}

static void draw_dock(void) {
    int dock_w = 320; int dock_h = DOCK_H;
    int dx = (W-dock_w)/2; int dy = H - dock_h - 8;
    /* shadow */
    vga_fill_rect(dx+4, dy+4, dock_w, dock_h, 0x000000);
    /* bar */
    vga_fill_rect(dx, dy, dock_w, dock_h, 0x111827);
    /* border */
    for (int i=0;i<dock_w;i++){ vga_put_px(dx+i,dy,0x334155); vga_put_px(dx+i,dy+dock_h-1,0x334155);}
    /* icons: 4 squares */
    const char *labels[4] = {"T","A","C","F"};
    int ix = dx + 20;
    for (int i=0;i<4;i++) {
        int iy = dy + 10;
        /* hover enlarge if mouse near */
        int mx = mouse_x, my = mouse_y;
        int hover = (mx >= ix-4 && mx < ix+48+4 && my >= iy-4 && my < iy+48+4);
        int sz = hover ? 56 : 48;
        int off = hover ? -4 : 0;
        vga_fill_rect(ix+off, iy+off, sz, sz, 0x1f2937);
        /* icon color */
        uint32_t ic = (i==0)?0x2563eb:(i==1)?0x22c55e:(i==2)?0xf59e0b:0x8b5cf6;
        vga_fill_rect(ix+off+8, iy+off+8, sz-16, sz-16, ic);
        /* label */
        vga_draw_text(ix+off+sz/2-4, iy+off+sz/2-4, labels[i], 0xffffff, 1);
        ix += 70;
    }
}

static void draw_window(Window *wn) {
    if (!wn->visible || wn->minimized) return;
    /* shadow */
    draw_shadow(wn->x, wn->y, wn->w, wn->h);
    /* body */
    vga_fill_rect(wn->x, wn->y, wn->w, wn->h, C_WIN);
    /* title bar */
    uint32_t tc = wn->focused ? C_TITLEACT : C_TITLE;
    vga_fill_rect(wn->x, wn->y, wn->w, TITLE_H, tc);
    /* buttons: red close, yellow minimize, green focus */
    int bx = wn->x + 8;
    int by = wn->y + (TITLE_H-BTN)/2;
    vga_fill_rect(bx, by, BTN, BTN, 0xef4444); /* close red */
    vga_fill_rect(bx+BTN+4, by, BTN, BTN, 0xeab308); /* min yellow */
    vga_fill_rect(bx+2*BTN+8, by, BTN, BTN, 0x22c55e); /* focus green */
    /* title text */
    vga_draw_text(wn->x + 3*BTN + 16, wn->y + 6, wn->title, 0xffffff, 1);

    /* content */
    int cx = wn->x + 8; int cy = wn->y + TITLE_H + 8;
    if (wn->app == 0) {
        /* terminal: draw term grid */
        for (int r=0;r<TROWS;r++) {
            for (int c=0;c<TCOLS;c++) {
                char ch = term_grid[r][c];
                if (ch != ' ') vga_draw_char(cx + c*8, cy + r*10, ch, 0x22c55e, 1);
            }
        }
        /* cursor */
        vga_draw_char(cx + term_col*8, cy + term_row*10, '_', 0xffffff, 1);
    } else if (wn->app == 1) {
        vga_draw_text(cx, cy, "CruxOS v0.12.0", 0x60a5fa, 2);
        cy += 24;
        vga_draw_text(cx, cy, "Phase 8: visual desktop", 0xe5e7eb, 1); cy+=14;
        vga_draw_text(cx, cy, "Kernel: freestanding x86_64", 0xe5e7eb, 1); cy+=14;
        /* ram usage symbolic */
        vga_draw_text(cx, cy, "Memory: PMM active", 0xe5e7eb, 1); cy+=14;
        vga_draw_text(cx, cy, "Telemetry: live", 0x22c55e, 1);
    } else if (wn->app == 2) {
        vga_draw_text(cx, cy, "Activity / Telemetry", 0x60a5fa, 1); cy+=16;
        uint64_t n = telemetry_count();
        /* show last 12 events */
        uint64_t start = (n > 12) ? n-12 : 0;
        for (uint64_t i=start; i<n; i++) {
            const struct telemetry_event *e = telemetry_get(i);
            if (!e) continue;
            vga_draw_text(cx, cy, telemetry_type_name(e->type), 0xe5e7eb, 1);
            /* pid */
            char pbuf[16]; int pi=0;
            /* simple itoa for pid */
            uint32_t p = e->pid;
            if (p==0) pbuf[pi++]='0'; else { char tmp[16]; int ti=0; while(p){tmp[ti++]='0'+p%10; p/=10;} while(ti) pbuf[pi++]=tmp[--ti]; }
            pbuf[pi]=0;
            vga_draw_text(cx+120, cy, pbuf, 0x94a3b8, 1);
            cy += 12;
            if (cy > wn->y + wn->h - 10) break;
        }
    }
}

static void draw_cursor(void) {
    int mx = mouse_x, my = mouse_y;
    /* arrow pointer bitmap */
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
            else if (arrow[y][x]=='.') { /* outline */ }
        }
    /* outline dark */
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
    /* windows */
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
    /* nothing heavy; animations handled by render */
}

static int point_in(int x,int y,int rx,int ry,int rw,int rh){ return x>=rx && y>=ry && x<rx+rw && y<ry+rh; }

void desktop_handle_mouse(void) {
    if (!desktop_on) return;
    static int prev_left = 0;
    int left = mouse_left;
    int mx = mouse_x, my = mouse_y;

    /* handle dragging */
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
    }

    if (left && !prev_left) {
        /* click down */
        /* menubar logo click -> launcher? toggle terminal */
        /* dock click */
        int dock_w=320,dock_h=DOCK_H;
        int ddx=(W-dock_w)/2, ddy=H-dock_h-8;
        if (my >= ddy && my < ddy+dock_h) {
            int ix = ddx + 20;
            for (int i=0;i<4;i++) {
                int iy = ddy + 10;
                if (point_in(mx,my, ix-4, iy-4, 56, 56)) {
                    /* map icon to window */
                    if (i==0) { /* terminal */ if (nwin>0) { wins[0].visible=1; wins[0].minimized=0; focused_win=0; for(int j=0;j<nwin;j++) wins[j].focused=(j==0);} }
                    if (i==1) { if (nwin>1) { wins[1].visible=1; wins[1].minimized=0; focused_win=1; for(int j=0;j<nwin;j++) wins[j].focused=(j==1);} }
                    if (i==2) { if (nwin>2) { wins[2].visible=1; wins[2].minimized=0; focused_win=2; for(int j=0;j<nwin;j++) wins[j].focused=(j==2);} }
                    if (i==3) { /* files -> terminal */ if (nwin>0) { wins[0].visible=1; focused_win=0; } }
                    break;
                }
                ix += 70;
            }
        }
        /* window clicks */
        /* find topmost window containing point */
        int hit = -1;
        for (int i=nwin-1;i>=0;i--) {
            if (!wins[i].visible || wins[i].minimized) continue;
            if (point_in(mx,my, wins[i].x, wins[i].y, wins[i].w, wins[i].h)) { hit=i; break; }
        }
        if (hit>=0) {
            /* focus */
            focused_win = hit;
            for (int j=0;j<nwin;j++) wins[j].focused = (j==hit);
            /* title bar? */
            if (my < wins[hit].y + TITLE_H) {
                /* buttons */
                int bx = wins[hit].x + 8;
                int by = wins[hit].y + (TITLE_H-BTN)/2;
                if (point_in(mx,my,bx,by,BTN,BTN)) {
                    /* close */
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
                    /* focus already; maybe raise */
                    return;
                }
                /* drag */
                wins[hit].dragging = 1;
                wins[hit].dox = mx - wins[hit].x;
                wins[hit].doy = my - wins[hit].y;
            }
        }
    }
    prev_left = left;
}

void desktop_term_putc(char c) { term_putc(c); }

void desktop_handle_key(int c) {
    if (!desktop_on) return;
    /* route to focused terminal window */
    if (focused_win>=0 && focused_win<nwin && wins[focused_win].app==0) {
        if (c == '\r' || c == '\n') {
            /* process command: echo newline and run via serial? We'll just echo; commands via terminal not fully wired to shell */
            term_putc('\n');
            /* attempt to run command buffered? We don't buffer command. For simplicity, forward char to serial console too */
        } else if (c == '\b') {
            term_putc('\b');
        } else {
            term_putc((char)c);
        }
    }
    /* ESC toggles? no */
    /* also forward to serial for qemu tests? keyboard chars already in buffer; process_line in main handles commands */
}
