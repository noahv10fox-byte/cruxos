#include "desktop.h"
#include "../assets/wallpapers_pack.h"
#include "vga.h"
#include "mouse.h"
#include "keyboard.h"
#include "pit.h"
#include "telemetry.h"
#include "net.h"
#include "serial.h"
#include "vfs.h"
#include "pmm.h"
#include "heap.h"
#include "rtc.h"
#include <stdint.h>
#include <stddef.h>

#define MENUBAR_H 28
#define DOCK_H 78
#define TITLE_H 26
#define BTN 14
#define MAXW 8
#define TROWS 20
#define TCOLS 70

static int W, H;
static int desktop_on = 0;
static int desktop_theme = 0; /* 0 dark, 1 light */
static int current_wp = 1; /* 02-min-prompt */

static int focused_win = -1;
static int menu_open = 0;
static int menu_anim = 0;
static int ctx_open = 0;
static int ctx_x = 0, ctx_y = 0;
static uint64_t last_click_tick = 0;
static int last_click_x = 0, last_click_y = 0;
static int drag_mode = 0; /* 0 none, 1 move, 2 resize */
static int resize_mode = 0; /* 0 none, 1 right, 2 bottom, 3 corner */
static int alttab_open = 0;
static int alttab_sel = 0;
static int sw_overlay_frames = 0;
static int sw_overlay_sel = 0;
/* spotlight search */
static int spotlight_open = 0;
static char spotlight_buf[64];
static int spotlight_len = 0;
/* control center */
static int cc_open = 0;
static int cc_anim = 0;

typedef struct {
    int x, y, w, h;
    int ox, oy, ow, oh; /* restore rect */
    char title[32];
    int visible;
    int minimized;
    int maximized;
    int focused;
    int dragging;
    int resizing;
    int open_anim;   /* 0 = fully open */
    int close_anim;  /* >0 closing */
    int min_anim;    /* >0 minimizing to dock */
    int restore_anim;/* >0 restoring from dock */
    int dox, doy;
    int app; /* 0 term, 1 about, 2 activity, 4 sombra */
} Window;

static Window wins[MAXW];
static int nwin = 0;
static char term_grid[TROWS][TCOLS];
static int term_row = 0, term_col = 0;
static uint64_t last_render = 0;
/* fps */
static uint64_t fps_window_start = 0;
static int fps_frame_count = 0;
static int fps_current = 0;
/* toast */
static char toast_msg[64];
static uint64_t toast_start = 0;
static int toast_dur = 0; /* ticks */

/* Files app state */
static struct vfs_node *files_dir = 0;
static struct vfs_node *files_sel = 0;
static char files_content[512];

/* Theme colors */
static uint32_t C_BG_TOP(void){ return desktop_theme ? 0x87b5e8 : 0x0b1a33; }
static uint32_t C_BG_BOT(void){ return desktop_theme ? 0xf6d7a8 : 0x2a1430; }
static uint32_t C_MENUBAR(void){ return desktop_theme ? 0xf5f5f7 : 0x1f2937; }
static uint32_t C_MENUTXT(void){ return desktop_theme ? 0x111827 : 0xf3f4f6; }
static uint32_t C_DOCK(void){ return desktop_theme ? 0xe8edf5 : 0x1a2233; }
static uint32_t C_WIN(void){ return desktop_theme ? 0xfafafa : 0x1f2937; }
static uint32_t C_WIN2(void){ return desktop_theme ? 0xffffff : 0x243044; }
static uint32_t C_TITLE(void){ return desktop_theme ? 0xe5e7eb : 0x334155; }
static uint32_t C_TITLEACT(void){ return desktop_theme ? 0xdbeafe : 0x3b4f6b; }
static uint32_t C_TEXT(void){ return desktop_theme ? 0x111827 : 0xe5e7eb; }
static uint32_t C_MUTED(void){ return desktop_theme ? 0x4b5563 : 0x9ca3af; }
static uint32_t C_ACCENT(void){ return 0x2563eb; }

static void term_putc(char c) {
    if (c == '\n') { term_col = 0; term_row++; if (term_row >= TROWS) { term_row = TROWS-1; for (int r=1;r<TROWS;r++) for(int cc=0;cc<TCOLS;cc++) term_grid[r-1][cc]=term_grid[r][cc]; for(int cc=0;cc<TCOLS;cc++) term_grid[TROWS-1][cc]=' '; } return; }
    if (c == '\b') { if (term_col>0) term_col--; term_grid[term_row][term_col]=' '; return; }
    if (c == '\r') return;
    if (term_col >= TCOLS) { term_col=0; term_row++; if(term_row>=TROWS){term_row=TROWS-1; for (int r=1;r<TROWS;r++) for(int cc=0;cc<TCOLS;cc++) term_grid[r-1][cc]=term_grid[r][cc]; for(int cc=0;cc<TCOLS;cc++) term_grid[TROWS-1][cc]=' '; } }
    if (term_row < TROWS && term_col < TCOLS) term_grid[term_row][term_col++] = c;
}

static int clampi(int v,int a,int b){ if(v<a) return a; if(v>b) return b; return v; }

static uint32_t lerp_color(uint32_t a, uint32_t b, int t, int max) {
    if (max <= 0) return b;
    if (t < 0) t = 0; if (t > max) t = max;
    int ar=(a>>16)&0xFF, ag=(a>>8)&0xFF, ab=a&0xFF;
    int br=(b>>16)&0xFF, bgc=(b>>8)&0xFF, bb=b&0xFF;
    int r = ar + (br-ar)*t/max;
    int g = ag + (bgc-ag)*t/max;
    int bl = ab + (bb-ab)*t/max;
    return ((uint32_t)r<<16)|((uint32_t)g<<8)|(uint32_t)bl;
}


static void fill_round_rect_i(int x,int y,int w,int h,int r,uint32_t c);
static void fill_round_rect_blend_i(int x,int y,int w,int h,int r,uint32_t c,uint8_t a);
static void draw_shadow(int x, int y, int w, int h, int r) {
    /* soft shadow: several layers */
    for (int i=6;i>=1;i--) {
        uint8_t a = (uint8_t)(8 + i*6);
        fill_round_rect_blend_i(x - i/2 + 2, y + i + 2, w + i, h + i/2, r+i/2, 0x000000, a);
    }
}

static void draw_circle(int cx,int cy,int rad,uint32_t c){
    for(int y=-rad;y<=rad;y++){
        for(int x=-rad;x<=rad;x++){
            if(x*x+y*y <= rad*rad) vga_put_px(cx+x, cy+y, c);
        }
    }
}

static void draw_icon(int kind, int x, int y, int sz) {
    /* simple code-drawn icons */
    if (kind == 0) { /* terminal */
        vga_fill_rect(x, y+4, sz, sz-8, 0x111827);
        vga_fill_rect(x+2, y+6, sz-4, sz-12, 0x0f172a);
        vga_draw_text(x+6, y+sz/2-6, ">_", 0x34d399, 1);
        vga_fill_rect(x, y+4, sz, 3, 0x374151);
    } else if (kind == 1) { /* about / info */
        draw_circle(x+sz/2, y+sz/2, sz/2-2, 0x60a5fa);
        draw_circle(x+sz/2, y+sz/2, sz/2-5, 0x2563eb);
        vga_draw_text(x+sz/2-4, y+sz/2-8, "i", 0xffffff, 1);
    } else if (kind == 2) { /* activity / gears */
        draw_circle(x+sz/2, y+sz/2, sz/2-4, 0x94a3b8);
        draw_circle(x+sz/2, y+sz/2, sz/4, 0x475569);
        for(int i=0;i<8;i++){ int dx=(i%2==0)?(sz/2-2):(sz/3); int dy=(i%2==0)?4:(sz/3); vga_fill_rect(x+sz/2-3 + (i-4)*2, y+2 + (i%3)*6, 6, 6, 0xcbd5e1); }
        draw_circle(x+sz/2, y+sz/2, 4, 0xe2e8f0);
    } else if (kind == 3) { /* trash */
        vga_fill_rect(x+10, y+8, sz-20, 4, 0x9ca3af);
        vga_fill_rect(x+sz/2-6, y+4, 12, 4, 0x9ca3af);
        vga_fill_rect(x+12, y+14, sz-24, sz-20, 0xd1d5db);
        vga_fill_rect(x+16, y+18, 3, sz-28, 0x9ca3af);
        vga_fill_rect(x+sz/2-1, y+18, 3, sz-28, 0x9ca3af);
        vga_fill_rect(x+sz-16-3, y+18, 3, sz-28, 0x9ca3af);
    } else if (kind == 4) { /* folder */
        vga_fill_rect(x+4, y+10, sz-8, sz-16, 0xfbbf24);
        vga_fill_rect(x+4, y+6, sz/2-4, 8, 0xf59e0b);
        vga_fill_rect(x+6, y+14, sz-12, sz-22, 0xfde68a);
    } else if (kind == 5) { /* sombra / shield */
        vga_fill_rect(x+6, y+6, sz-12, sz-12, 0x111827);
        vga_fill_rect(x+8, y+8, sz-16, sz-16, 0x1f2937);
        /* red visor */
        vga_fill_rect(x+10, y+14, sz-20, 6, 0xef4444);
        /* antenna */
        vga_fill_rect(x+sz/2-2, y+2, 4, 6, 0x94a3b8);
        /* eyes */
        vga_fill_rect(x+12, y+16, 6, 3, 0xfca5a5);
        vga_fill_rect(x+sz-18, y+16, 6, 3, 0xfca5a5);
    } else if (kind == 6) { /* file/document */
        vga_fill_rect(x+8, y+6, sz-16, sz-10, 0xe5e7eb);
        vga_fill_rect(x+8, y+6, sz/2, 6, 0x94a3b8);
        vga_fill_rect(x+12, y+16, sz-24, 3, 0x94a3b8);
        vga_fill_rect(x+12, y+24, sz-24, 3, 0x94a3b8);
        vga_fill_rect(x+12, y+32, sz-30, 3, 0x94a3b8);
    }
}

static void draw_wallpaper(void) {
    /* embedded wallpaper scaled to screen */
    int idx = current_wp; if (idx < 0 || idx >= WP_COUNT) idx = 1;
    const uint16_t *src = wp_data[idx];
    for (int y=0; y<H; y++) {
        int sy = y * WP_H / (H>0?H:1);
        if (sy >= WP_H) sy = WP_H-1;
        for (int x=0; x<W; x++) {
            int sx = x * WP_W / (W>0?W:1);
            if (sx >= WP_W) sx = WP_W-1;
            uint16_t v = src[sy*WP_W + sx];
            int r = (v >> 11) & 0x1F; r = (r << 3) | (r >> 2);
            int g = (v >> 5) & 0x3F; g = (g << 2) | (g >> 4);
            int b = v & 0x1F; b = (b << 3) | (b >> 2);
            vga_put_px(x, y, ((uint32_t)r<<16)|((uint32_t)g<<8)|b);
        }
    }
    /* desktop icons */
    int ix = 24, iy = MENUBAR_H + 24;
    /* Files icon */
    int selFiles = (mouse_x >= ix && mouse_x < ix+64 && mouse_y >= iy && mouse_y < iy+80);
    if (selFiles) fill_round_rect_blend_i(ix-4, iy-4, 72, 84, 8, 0xffffff, 30);
    draw_icon(4, ix+8, iy+4, 48);
    vga_draw_text(ix+8, iy+58, "Files", 0xffffff, 1);
    /* Terminal icon */
    int iy2 = iy + 96;
    int selTerm = (mouse_x >= ix && mouse_x < ix+64 && mouse_y >= iy2 && mouse_y < iy2+80);
    if (selTerm) fill_round_rect_blend_i(ix-4, iy2-4, 72, 84, 8, 0xffffff, 30);
    draw_icon(0, ix+8, iy2+4, 48);
    vga_draw_text(ix+2, iy2+58, "Terminal", 0xffffff, 1);
}

static void draw_menubar(void) {
    for (int y=0;y<MENUBAR_H;y++) for (int x=0;x<W;x++) vga_put_px(x,y, C_MENUBAR());
    vga_fill_rect(0, MENUBAR_H-1, W, 1, desktop_theme?0xd1d5db:0x111827);
    vga_draw_text(10, 6, "CruxOS", C_MENUTXT(), 1);
    vga_draw_text(80, 6, "File  Edit  View  Window  Help", C_MUTED(), 1);
    /* wifi/battery icons */
    vga_draw_text(W-230, 6, "Search", C_MUTED(), 1);
    vga_draw_text(W-150, 6, "WiFi", C_MUTED(), 1);
    vga_draw_text(W-110, 6, "100%", C_MUTED(), 1);
    /* clock: real RTC date + time */
    rtc_time_t rt; rtc_read(&rt);
    char tbuf[40];
    int ti = 0;
    const char *months[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    int mi = (rt.month >= 1 && rt.month <= 12) ? rt.month - 1 : 0;
    const char *mn = months[mi];
    for (int k = 0; mn[k]; k++) tbuf[ti++] = mn[k];
    tbuf[ti++] = ' ';
    int dd = rt.day; if (dd >= 10) tbuf[ti++] = '0' + (dd/10); tbuf[ti++] = '0' + (dd%10);
    tbuf[ti++] = ' ';
    int hh = rt.hour; tbuf[ti++] = '0' + (hh/10); tbuf[ti++] = '0' + (hh%10);
    tbuf[ti++] = ':';
    int mm = rt.minute; tbuf[ti++] = '0' + (mm/10); tbuf[ti++] = '0' + (mm%10);
    tbuf[ti] = 0;
    vga_draw_text(W - 150, 6, tbuf, C_MENUTXT(), 1);
    /* status dot */
    draw_circle(W-90, 14, 4, 0x22c55e);
}

static void draw_dock(void) {
    int icons = 7;
    int slot = 64;
    int dw = icons*slot + 20;
    int dx = (W-dw)/2;
    int dy = H - DOCK_H - 6;
    fill_round_rect_blend_i(dx, dy, dw, DOCK_H, 18, C_DOCK(), 210);
    vga_fill_rect_blend(dx, dy, dw, 1, 0xffffff, desktop_theme?40:25);
    const char *labels[] = {"Terminal", "About", "Activity", "Files", "Trash", "Sombra", "Browser"};
    int hover_idx = -1;
    for (int i=0;i<icons;i++) {
        int ix = dx + 10 + i*slot;
        int iy = dy + 10;
        int center = ix + 26;
        int dist = mouse_x - center;
        if (dist < 0) dist = -dist;
        int ishover = (mouse_y >= dy && mouse_y < dy + DOCK_H + 10 && dist < 46);
        if (ishover) hover_idx = i;
    }
    for (int i=0;i<icons;i++) {
        int ix = dx + 10 + i*slot;
        int iy = dy + 10;
        /* hover magnification with smooth easing */
        int grow = 0;
        int center = ix + 26;
        int dist = mouse_x - center;
        if (dist < 0) dist = -dist;
        if (mouse_y >= dy && mouse_y < dy + DOCK_H + 10) {
            if (dist < 46) {
                /* ease-out: larger near center, smooth falloff */
                int d = dist;
                int base = 46 - d;
                grow = (base * base) / 150;
                if (grow > 16) grow = 16;
            }
        }
        /* neighbor influence (macOS style) */
        if (mouse_y >= dy && mouse_y < dy + DOCK_H + 10) {
            int ndist = dist - 72;
            if (ndist < 0) ndist = -ndist;
            if (ndist < 72) {
                int add = (72 - ndist) / 12;
                if (add > 6) add = 6;
                grow += add;
                if (grow > 18) grow = 18;
            }
        }
        int bx = ix - grow/2;
        int by = iy - grow;
        int bsz = 52 + grow;
        fill_round_rect_blend_i(bx, by, bsz, bsz, 12, 0xffffff, desktop_theme?60:20);
        int kind = (i==4)?3:(i==5)?5:(i==3)?4:(i==6)?6:i;
        draw_icon(kind, bx+2, by+2, bsz-4);
        /* running indicator */
        int running = 0;
        int appid = (i==0)?0:(i==1)?1:(i==2)?2:(i==3)?5:(i==4)?-1:(i==5)?4:(i==6)?6:-1;
        if (appid >= 0) for(int w=0;w<nwin;w++) if(wins[w].visible && !wins[w].minimized && wins[w].app==appid) running=1;
        if (i==4) running=0;
        if (i==5) running = shadow_get();
        if (running) { draw_circle(ix+26, dy+DOCK_H-8, 5, 0xef4444); draw_circle(ix+26, dy+DOCK_H-8, 2, 0xfca5a5); }
    }
    /* label for hovered icon */
    if (hover_idx >= 0 && hover_idx < 6) {
        const char *lab = labels[hover_idx];
        int ix = dx + 10 + hover_idx*slot;
        int iy = dy + 10;
        int center = ix + 26;
        int tw = 0; while (lab[tw]) tw++;
        int tx = center - (tw*8)/2;
        int ty = dy - 22;
        /* pill background */
        fill_round_rect_blend_i(tx - 6, ty - 4, tw*8 + 12, 18, 8, desktop_theme?0x1f2937:0xf5f5f7, 200);
        vga_draw_text(tx, ty, lab, desktop_theme?0xf5f5f7:0x1f2937, 1);
    }
}

static int isqrt(int n){ if(n<=0) return 0; int x=n, y=(x+1)/2; while(y<x){x=y; y=(x + n/x)/2;} return x; }

static void fill_round_rect_i(int x,int y,int w,int h,int r,uint32_t c){
    if (r > w/2) r = w/2; if (r > h/2) r = h/2; if (r < 0) r = 0;
    for(int yy=0; yy<h; yy++){
        int dx = 0;
        if (yy < r) { int dy=r-yy; dx = r - isqrt(r*r - dy*dy); }
        else if (yy >= h-r) { int dy=yy-(h-r-1); dx = r - isqrt(r*r - dy*dy); }
        if (dx < 0) dx = 0;
        vga_fill_rect(x+dx, y+yy, w-dx*2, 1, c);
    }
}
static void fill_round_rect_blend_i(int x,int y,int w,int h,int r,uint32_t c,uint8_t a){
    if (r > w/2) r = w/2; if (r > h/2) r = h/2; if (r < 0) r = 0;
    for(int yy=0; yy<h; yy++){
        int dx = 0;
        if (yy < r) { int dy=r-yy; dx = r - isqrt(r*r - dy*dy); }
        else if (yy >= h-r) { int dy=yy-(h-r-1); dx = r - isqrt(r*r - dy*dy); }
        if (dx < 0) dx = 0;
        vga_fill_rect_blend(x+dx, y+yy, w-dx*2, 1, c, a);
    }
}


static void draw_window(Window *wn) {
    if (!wn->visible) return;
    if (wn->minimized && wn->min_anim == 0 && wn->restore_anim == 0) return;
    int wx=wn->x, wy=wn->y, ww=wn->w, wh=wn->h;
    /* open animation: ease-out scale in */
    if (wn->open_anim > 0) {
        int t = 10 - wn->open_anim;
        int ease = (t * t * (30 - 2*t)) / 100; /* approx ease-out */
        int a = 10 - ease;
        if (a < 0) a = 0;
        wx += a*2; wy += a*2; ww -= a*4; wh -= a*4;
        if (ww < 80) ww = 80; if (wh < 60) wh = 60;
        wn->open_anim--;
    }
    if (wn->close_anim > 0) {
        int t = 10 - wn->close_anim;
        int a = (t * t * (30 - 2*t)) / 100;
        wx += a*2; wy += a*2; ww -= a*4; wh -= a*4;
        if (ww < 40) ww = 40; if (wh < 30) wh = 30;
        wn->close_anim--;
        if (wn->close_anim == 0) { wn->visible = 0; }
    }
    /* minimize animation toward dock */
    if (wn->min_anim > 0) {
        int t = 10 - wn->min_anim;
        int a = (t * t * (30 - 2*t)) / 100;
        int dockx = W/2, docky = H - 20;
        wx = wn->x + (dockx - wn->x) * a / 10;
        wy = wn->y + (docky - wn->y) * a / 10;
        ww = wn->w * (10 - a) / 10; if (ww < 20) ww = 20;
        wh = wn->h * (10 - a) / 10; if (wh < 16) wh = 16;
        wn->min_anim--;
        if (wn->min_anim == 0) { wn->minimized = 1; }
    }
    if (wn->restore_anim > 0) {
        int t = 10 - wn->restore_anim;
        int a = (t * t * (30 - 2*t)) / 100;
        int dockx = W/2, docky = H - 20;
        wx = dockx + (wn->x - dockx) * a / 10;
        wy = docky + (wn->y - docky) * a / 10;
        ww = 20 + (wn->w - 20) * a / 10; if (ww < 20) ww = 20;
        wh = 16 + (wn->h - 16) * a / 10; if (wh < 16) wh = 16;
        wn->restore_anim--;
    }
    int r = 10;
    draw_shadow(wx, wy, ww, wh, r);
    fill_round_rect_i(wx, wy, ww, wh, r, C_WIN());
    /* title bar */
    uint32_t tcol = wn->focused ? C_TITLEACT() : C_TITLE();
    fill_round_rect_i(wx, wy, ww, TITLE_H, r, tcol);
    vga_fill_rect(wx, wy+TITLE_H-1, ww, 1, desktop_theme?0xcbd5e1:0x111827);
    /* clip bottom of title round */
    vga_fill_rect(wx, wy+r, ww, TITLE_H-r, tcol);
    /* buttons */
    int bx = wx+10; int by = wy + (TITLE_H-BTN)/2;
    draw_circle(bx+BTN/2, by+BTN/2, BTN/2, 0xff4040); /* close red */
    draw_circle(bx+BTN+8+BTN/2, by+BTN/2, BTN/2, 0xfebc2e); /* min yellow */
    draw_circle(bx+2*(BTN+8)+BTN/2, by+BTN/2, BTN/2, 0x28c840); /* max green */
    /* button symbols on hover/focus */
    if (wn->focused) {
        vga_draw_text(bx+3, by-1, "x", 0x7a1a16, 1);
        vga_draw_text(bx+BTN+10, by-1, "-", 0x7a5a00, 1);
        vga_draw_text(bx+2*(BTN+8)+3, by-1, "+", 0x0f5a1a, 1);
    }
    /* title */
    vga_draw_text(wx + ww/2 - ((int)0)*4, wy+5, wn->title, C_TEXT(), 1);
    /* border */
    /* simple 1px border */
    for(int x=wx; x<wx+ww; x++){ vga_put_px(x,wy, desktop_theme?0xcbd5e1:0x475569); vga_put_px(x,wy+wh-1, desktop_theme?0xcbd5e1:0x475569); }
    for(int y=wy; y<wy+wh; y++){ vga_put_px(wx,y, desktop_theme?0xcbd5e1:0x475569); vga_put_px(wx+ww-1,y, desktop_theme?0xcbd5e1:0x475569); }

    /* content */
    int cx = wx+10, cy = wy+TITLE_H+10;
    int cw = ww-20, ch = wh-TITLE_H-20;
    if (wn->app == 0) {
        /* terminal */
        vga_fill_rect(cx-4, cy-4, cw+8, ch+8, desktop_theme?0xf8fafc:0x0f172a);
        for (int rrow=0; rrow<TROWS && cy + rrow*16 < wy+wh-10; rrow++) {
            for (int cc=0; cc<TCOLS && cx + cc*8 < wx+ww-10; cc++) {
                char chh = term_grid[rrow][cc];
                if (chh && chh != ' ') {
                    char s[2]; s[0]=chh; s[1]=0;
                    vga_draw_text(cx+cc*8, cy+rrow*16, s, desktop_theme?0x111827:0x86efac, 1);
                }
            }
        }
    } else if (wn->app == 1) {
        vga_draw_text(cx, cy, "CruxOS v0.21.0", C_TEXT(), 2);
        vga_draw_text(cx, cy+44, "A small x86_64 OS.", C_MUTED(), 1);
        vga_draw_text(cx, cy+66, "Clean. Fast. Low RAM.", C_MUTED(), 1);
        vga_draw_text(cx, cy+96, "Made by Ciberespai Team", C_ACCENT(), 1);
    } else if (wn->app == 2) {
        vga_draw_text(cx, cy, "Activity", C_TEXT(), 1);
        char buf[72]; int bi=0;
        const char *p = "fps: "; while(*p) buf[bi++]=*p++;
        char tmp[24]; int ti=0; uint64_t v=(uint64_t)fps_current; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+28, buf, 0x22c55e, 1);
        uint64_t t = pit_ticks();
        bi=0; p="uptime ticks: "; while(*p) buf[bi++]=*p++;
        ti=0; v=t; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<68;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+50, buf, C_MUTED(), 1);
        extern uint64_t pmm_total_frames(void); extern uint64_t pmm_used_frames(void); extern uint64_t pmm_frame_size(void);
        uint64_t used = pmm_used_frames()*pmm_frame_size()/1024;
        uint64_t total = pmm_total_frames()*pmm_frame_size()/1024;
        bi=0; p="ram: "; while(*p) buf[bi++]=*p++;
        ti=0; v=used; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        const char *mid=" / "; while(*mid && bi<63) buf[bi++]=*mid++;
        ti=0; v=total; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<66;k++) buf[bi++]=tmp[k];
        const char *suf=" KiB"; while(*suf && bi<71) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+72, buf, C_MUTED(), 1);
        uint64_t hu = heap_used_bytes()/1024; uint64_t ht = heap_total_bytes()/1024;
        bi=0; p="heap: "; while(*p) buf[bi++]=*p++;
        ti=0; v=hu; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k];
        mid=" / "; while(*mid && bi<63) buf[bi++]=*mid++;
        ti=0; v=ht; if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<66;k++) buf[bi++]=tmp[k];
        suf=" KiB"; while(*suf && bi<71) buf[bi++]=*suf++; buf[bi]=0;
        vga_draw_text(cx, cy+94, buf, C_MUTED(), 1);
        vga_draw_text(cx, cy+124, "Telemetry: active", C_MUTED(), 1);
        vga_draw_text(cx, cy+146, "Render: time-based", C_MUTED(), 1);
    } else if (wn->app == 4) {
        /* Sombra toolkit */
        int sh = shadow_get();
        vga_draw_text(cx, cy, "SOMBRA", sh?0xef4444:0x94a3b8, 2);
        vga_draw_text(cx, cy+36, sh?"mode: ON":"mode: OFF", sh?0x22c55e:0xf97316, 1);
        /* sniff */
        char buf[64]; int bi=0; const char *p="sniff: "; while(*p) buf[bi++]=*p++;
        if (sniff_enabled()) { buf[bi++]='O'; buf[bi++]='N'; }
        else { buf[bi++]='O'; buf[bi++]='F'; buf[bi++]='F'; }
        buf[bi]=0;
        vga_draw_text(cx, cy+60, buf, C_MUTED(), 1);
        /* sniff count */
        bi=0; p="packets: "; while(*p) buf[bi++]=*p++;
        char tmp[24]; int ti=0; uint64_t v=sniff_count(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+78, buf, C_MUTED(), 1);
        /* last arp */
        bi=0; p="arp hosts: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)scan_last_arp_count(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+96, buf, C_MUTED(), 1);
        /* show last arp host ip */
        int ac = scan_last_arp_count();
        for (int ai=0; ai<ac && ai<3; ai++) {
            uint32_t ip=0; uint8_t mac[6]; scan_last_arp_get(ai,&ip,mac);
            bi=0; p=" - "; while(*p) buf[bi++]=*p++;
            for(int k=0;k<4;k++){ char nb[4]; int ni=0; uint8_t vv=(uint8_t)((ip>>(k*8))&0xFF); if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]=0; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int z=0;nb[z]&&bi<60;z++) buf[bi++]=nb[z]; if(k<3) buf[bi++]='.'; }
            buf[bi]=0;
            vga_draw_text(cx, cy+114+ai*16, buf, desktop_theme?0x1f2937:0xcbd5e1, 1);
        }
        /* ports */
        bi=0; p="port results: "; while(*p) buf[bi++]=*p++;
        ti=0; v=(uint64_t)scan_last_port_count(); if(v==0) tmp[ti++]='0'; while(v>0){tmp[ti++]='0'+(v%10);v/=10;} tmp[ti]=0; for(int a=0,b=ti-1;a<b;a++,b--){char z=tmp[a];tmp[a]=tmp[b];tmp[b]=z;}
        for(int k=0;tmp[k]&&bi<60;k++) buf[bi++]=tmp[k]; buf[bi]=0;
        vga_draw_text(cx, cy+168, buf, C_MUTED(), 1);
        /* list port results */
        int pc = scan_last_port_count();
        for (int pi = 0; pi < pc && pi < 6; pi++) {
            uint16_t port=0; int state=0; int rtt=0;
            scan_last_port_get(pi, &port, &state, &rtt);
            bi = 0; p = "  "; while (*p) buf[bi++]=*p++;
            char nb[8]; int ni=0; uint16_t vv=port; if(vv==0) nb[ni++]='0'; while(vv>0){nb[ni++]='0'+(vv%10);vv/=10;} nb[ni]='\0'; for(int a=0,b=ni-1;a<b;a++,b--){char x=nb[a];nb[a]=nb[b];nb[b]=x;} for(int k=0;nb[k]&&bi<60;k++) buf[bi++]=nb[k];
            const char *st = (state==0)?" OPEN":(state==1)?" CLOSED":" FILT";
            while (*st && bi < 62) buf[bi++]=*st++;
            buf[bi]=0;
            vga_draw_text(cx, cy+186+pi*14, buf, state==0?0x22c55e:C_MUTED(), 1);
        }
    }
    else if (wn->app == 5) {
        /* Files app */
        if (!files_dir) files_dir = vfs_root();
        vga_draw_text(cx, cy, "Files", C_TEXT(), 2);
        int row = cy + 32;
        /* up entry */
        if (files_dir && files_dir != vfs_root()) {
            vga_draw_text(cx, row, "..", C_MUTED(), 1);
            row += 16;
        }
        for (struct vfs_node *c = files_dir ? files_dir->child : 0; c && row + 14 < wy + wh - 10; c = c->next) {
            char label[40]; int li = 0;
            if (c->type == 1) {
                const char *nm = c->name; while (*nm && li < 30) label[li++] = *nm++;
                label[li++] = '/';
            } else {
                const char *nm = c->name; while (*nm && li < 30) label[li++] = *nm++;
            }
            label[li] = 0;
            uint32_t col = (files_sel == c) ? C_ACCENT() : (c->type == 1 ? 0xfbbf24 : C_TEXT());
            vga_draw_text(cx, row, label, col, 1);
            row += 16;
        }
        /* preview */
        int py = cy + 120;
        if (py + 16 < wy + wh - 10) {
            vga_draw_text(cx, py, "Preview:", C_MUTED(), 1);
            py += 16;
            if (files_sel && files_sel->type == 0) {
                int yy = py;
                for (int i = 0; files_content[i] && yy + 14 < wy + wh - 10; ) {
                    char line[40]; int li = 0;
                    while (files_content[i] && files_content[i] != '\n' && li < 38) line[li++] = files_content[i++];
                    line[li] = 0;
                    if (files_content[i] == '\n') i++;
                    vga_draw_text(cx, yy, line, C_TEXT(), 1);
                    yy += 14;
                }
            } else {
                vga_draw_text(cx, py, "(select a file)", C_MUTED(), 1);
            }
        }
    }
    else if (wn->app == 6) {
        /* Browser */
        vga_draw_text(cx, cy, "Crux Browser", C_TEXT(), 2);
        vga_draw_text(cx, cy+30, "Home", C_MUTED(), 1);
        vga_fill_rect(cx, cy+52, cw, 24, desktop_theme ? 0xf1f5f9 : 0x0f172a);
        vga_draw_text(cx+8, cy+56, "https://cruxos.local/", C_MUTED(), 1);
        vga_draw_text(cx, cy+90, "Quick links:", C_TEXT(), 1);
        vga_draw_text(cx+8, cy+112, "- CruxOS Home", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+130, "- Files", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+148, "- Activity", C_ACCENT(), 1);
        vga_draw_text(cx+8, cy+166, "- Terminal help", C_ACCENT(), 1);
        vga_draw_text(cx, cy+200, "Tor-like panel: .onion not resolved in this build.", C_MUTED(), 1);
    }

    /* resize grip */
    for (int gy=0; gy<12; gy++) for (int gx=0; gx<12; gx++) {
        if (gx+gy > 10) vga_put_px(wx+ww-14+gx, wy+wh-14+gy, desktop_theme?0x94a3b8:0x64748b);
    }
}

static void draw_cursor(void) {
    int x = mouse_x, y = mouse_y;
    /* shadow */
    for (int i=0;i<12;i++) {
        for(int j=0;j<2+i/2;j++) vga_put_px(x+j+2, y+i+2, 0x000000);
    }
    /* pointer */
    static const char *ptr[] = {
        "X",
        "XX",
        "XXX",
        "XXXX",
        "XXXXX",
        "XXXXXX",
        "XXXXXXX",
        "XXXXXXXX",
        "XXXXXXXXX",
        "XXXXXXXXXX",
        "XXXXXXXX",
        "XXXXXX",
        "XX XXX",
        "X  XXX",
        "    XXX",
        "     XX"
    };
    for(int row=0; row<16; row++){
        const char *p = ptr[row];
        for(int col=0; p[col]; col++){
            if (p[col]=='X') vga_put_px(x+col, y+row, 0xf8fafc);
        }
    }
    /* outline */
    for(int row=0; row<16; row++){
        const char *p = ptr[row];
        int len=0; while(p[len]) len++;
        for(int col=0; col<len; col++){
            if (p[col]=='X') {
                /* border if neighbor not X */
                int up = (row>0 && col < (int)sizeof(ptr[0]) && ptr[row-1][col]=='X');
                (void)up;
            }
        }
    }
    /* (outline pass removed for safety) */
}

static void draw_menu(void){
    if (!menu_open) return;
    int mx=8, my=MENUBAR_H+2, mw=180, mh=192;
    int off = menu_anim * 6;
    int aoff = my - off;
    if (aoff < -mh) return;
    draw_shadow(mx, aoff, mw, mh, 8);
    fill_round_rect_i(mx, aoff, mw, mh, 8, desktop_theme?0xffffff:0x1f2937);
    vga_draw_text(mx+12, aoff+10, "About CruxOS", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+34, "Open Terminal", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+58, "Open Files", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+82, "Open Sombra", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+106, "Toggle Theme", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+130, "Shut Down", C_TEXT(), 1);
    vga_draw_text(mx+12, aoff+154, "Close Menu", C_MUTED(), 1);
    if (menu_anim > 0) menu_anim--;
}


static void draw_context(void){
    if (!ctx_open) return;
    int mw=170, mh=96;
    draw_shadow(ctx_x,ctx_y,mw,mh,8);
    fill_round_rect_i(ctx_x,ctx_y,mw,mh,8, desktop_theme?0xffffff:0x1f2937);
    vga_draw_text(ctx_x+12, ctx_y+10, "Open Terminal", C_TEXT(), 1);
    vga_draw_text(ctx_x+12, ctx_y+34, "Open Activity", C_TEXT(), 1);
    vga_draw_text(ctx_x+12, ctx_y+58, "Toggle Theme", C_MUTED(), 1);
}

static int new_window(const char *title, int x, int y, int w, int h, int app) {
    if (nwin >= MAXW) return -1;
    Window *wn = &wins[nwin];
    wn->x=x; wn->y=y; wn->w=w; wn->h=h;
    wn->ox=x; wn->oy=y; wn->ow=w; wn->oh=h;
    int i=0; while (title[i] && i<31) { wn->title[i]=title[i]; i++; } wn->title[i]=0;
    wn->visible=1; wn->minimized=0; wn->maximized=0;
    wn->focused=0; wn->dragging=0; wn->resizing=0;
    wn->open_anim=10; wn->close_anim=0; wn->min_anim=0; wn->restore_anim=0; wn->dox=0; wn->doy=0; wn->app=app;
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
    new_window("Sombra", 60, 460, 340, 260, 4);
    new_window("Files", 360, 120, 360, 300, 5);
    new_window("Browser", 120, 90, 520, 360, 6);
    files_dir = vfs_root();
    files_content[0] = 0;
    wins[0].focused = 1; focused_win = 0;
    desktop_on = 1;
}

void desktop_boot_splash(int step, int total) {
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    /* gradient background */
    for (int y=0;y<H;y++) {
        uint32_t c = lerp_color(0x0a0f1f, 0x1a2744, y, H);
        for (int x=0;x<W;x++) vga_put_px(x,y,c);
    }
    vga_draw_text((W-6*8*4)/2, H/2 - 70, "CruxOS", 0x60a5fa, 4);
    vga_draw_text((W-200)/2, H/2 - 10, "Booting kernel...", 0x94a3b8, 1);
    int bw = W*2/3; int bh = 16;
    int bx = (W-bw)/2; int by = H/2 + 30;
    vga_fill_rect(bx, by, bw, bh, 0x1e293b);
    int fill = (total>0) ? (bw*step/total) : 0;
    vga_fill_rect(bx, by, fill, bh, 0x2563eb);
    for (int i=0;i<bw;i++){ vga_put_px(bx+i,by,0x2563eb); vga_put_px(bx+i,by+bh-1,0x2563eb);}
    for (int i=0;i<bh;i++){ vga_put_px(bx,by+i,0x2563eb); vga_put_px(bx+bw-1,by+i,0x2563eb);}
    vga_flush();
}

int desktop_active(void) { return desktop_on; }
void desktop_set_active(int v) { desktop_on = v; if (v) desktop_render(); }

void desktop_render(void) {
    fps_frame_count++;
    if (fps_window_start == 0) fps_window_start = pit_ticks();
    {
        uint64_t nowt = pit_ticks();
        uint64_t el = nowt - fps_window_start;
        if (el >= 100) {
            fps_current = (fps_frame_count * 100) / (int)(el > 0 ? el : 1);
            if (fps_current < 1) fps_current = 1;
            if (fps_current > 999) fps_current = 999;
            fps_frame_count = 0;
            fps_window_start = nowt;
        }
    }
    W = (int)vga_width(); H = (int)vga_height();
    if (W==0) W=1024; if (H==0) H=768;
    draw_wallpaper();
    draw_menubar();
    /* z-order: draw minimized-to-dock? no */
    for (int i=0;i<nwin;i++) {
        if (!wins[i].visible || wins[i].minimized) continue;
        draw_window(&wins[i]);
    }
    draw_dock();
    draw_menu();
    draw_context();
    if (sw_overlay_frames > 0) {
        /* switcher overlay */
        int n = 0; int idxs[MAXW];
        for (int i = 0; i < nwin; i++) if (wins[i].visible && !wins[i].minimized) idxs[n++] = i;
        int bw = 320, bh = 40 + n * 34;
        int bx = (W - bw) / 2, by = (H - bh) / 2;
        fill_round_rect_blend_i(bx - 4, by - 4, bw + 8, bh + 8, 16, 0x000000, 120);
        fill_round_rect_i(bx, by, bw, bh, 14, desktop_theme ? 0xf5f5f7 : 0x1f2937);
        vga_draw_text(bx + 16, by + 10, "Switch window (F1/Alt+Tab)", C_MUTED(), 1);
        for (int i = 0; i < n; i++) {
            int iy = by + 34 + i * 34;
            int sel = (idxs[i] == sw_overlay_sel);
            if (sel) fill_round_rect_i(bx + 8, iy - 4, bw - 16, 28, 8, C_TITLEACT());
            vga_draw_text(bx + 16, iy + 2, wins[idxs[i]].title, sel ? C_TEXT() : C_MUTED(), 1);
        }
        sw_overlay_frames--;
    }
    /* toast */
    if (toast_dur > 0) {
        uint64_t now = pit_ticks();
        int elapsed = (int)(now - toast_start);
        if (elapsed >= toast_dur) { toast_dur = 0; }
        else {
            int a = 255 - (elapsed * 255 / toast_dur);
            if (a < 0) a = 0;
            int tw = 220, th = 36;
            int tx = W - tw - 20, ty = H - th - 90;
            fill_round_rect_blend_i(tx, ty, tw, th, 10, desktop_theme ? 0x1f2937 : 0xf5f5f7, (uint8_t)(a * 200 / 255));
            vga_draw_text(tx + 12, ty + 10, toast_msg, desktop_theme ? 0xf5f5f7 : 0x1f2937, 1);
        }
    }
    /* spotlight search overlay */
    if (spotlight_open) {
        /* dim background */
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                uint32_t c = vga_get_px(x, y);
                int r = ((c >> 16) & 0xFF) * 6 / 10;
                int g = ((c >> 8) & 0xFF) * 6 / 10;
                int b = (c & 0xFF) * 6 / 10;
                vga_put_px(x, y, ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b);
            }
        int bw = 520, bh = 56;
        int bx = (W - bw) / 2, by = H / 4;
        fill_round_rect_blend_i(bx - 6, by - 6, bw + 12, bh + 12, 16, 0x000000, 140);
        fill_round_rect_i(bx, by, bw, bh, 12, desktop_theme ? 0xffffff : 0x1f2937);
        /* search icon */
        draw_circle(bx + 24, by + 28, 10, 0x94a3b8);
        draw_circle(bx + 24, by + 28, 6, desktop_theme ? 0xffffff : 0x1f2937);
        vga_draw_text(bx + 44, by + 18, spotlight_buf, C_TEXT(), 2);
        /* blinking cursor */
        if ((pit_ticks() / 50) % 2 == 0) {
            int cxp = bx + 44 + spotlight_len * 16;
            vga_fill_rect(cxp, by + 16, 2, 32, C_ACCENT());
        }
        /* hint */
        vga_draw_text(bx + 16, by + bh + 8, "Type to search apps and files. Esc to close.", C_MUTED(), 1);
        /* results */
        int ry = by + bh + 30;
        const char *apps[] = {"Terminal", "About", "Activity", "Files", "Sombra", "Browser"};
        int apps_n = 6;
        for (int i = 0; i < apps_n; i++) {
            /* filter */
            int match = 1;
            if (spotlight_len > 0) {
                match = 0;
                /* simple substring match (case-insensitive-ish) */
                int j = 0, k = 0;
                while (apps[i][j] && spotlight_buf[k]) {
                    char a = apps[i][j]; if (a >= 'A' && a <= 'Z') a += 32;
                    char b = spotlight_buf[k]; if (b >= 'A' && b <= 'Z') b += 32;
                    if (a == b) { k++; }
                    j++;
                    if (k == spotlight_len) { match = 1; break; }
                }
                if (k != spotlight_len) match = 0;
            }
            if (!match) continue;
            fill_round_rect_i(bx, ry, bw, 28, 8, desktop_theme ? 0xf1f5f9 : 0x334155);
            vga_draw_text(bx + 16, ry + 6, apps[i], C_TEXT(), 1);
            ry += 32;
        }
    }
    /* control center panel */
    if (cc_open) {
        int pw = 260, ph = 320;
        int px = W - pw - 12, py = MENUBAR_H + 8;
        fill_round_rect_blend_i(px - 4, py - 4, pw + 8, ph + 8, 14, 0x000000, 140);
        fill_round_rect_i(px, py, pw, ph, 12, desktop_theme ? 0xffffff : 0x1f2937);
        vga_draw_text(px + 16, py + 12, "Control Center", C_TEXT(), 2);
        /* toggles */
        int ty = py + 56;
        /* Theme */
        vga_draw_text(px + 16, ty + 4, "Dark / Light theme", C_MUTED(), 1);
        fill_round_rect_i(px + pw - 60, ty, 48, 24, 12, desktop_theme ? 0x2563eb : 0x475569);
        draw_circle(px + pw - 60 + (desktop_theme ? 36 : 12), ty + 12, 8, 0xffffff);
        ty += 44;
        /* Wallpaper */
        vga_draw_text(px + 16, ty + 4, "Wallpaper", C_MUTED(), 1);
        char wbuf[16]; int wi = 0; wbuf[wi++] = '0' + (current_wp % 10); wbuf[wi] = 0;
        vga_draw_text(px + pw - 40, ty + 4, wbuf, C_TEXT(), 1);
        ty += 44;
        /* WiFi (decorative) */
        vga_draw_text(px + 16, ty + 4, "WiFi", C_MUTED(), 1);
        vga_draw_text(px + pw - 60, ty + 4, "On", 0x22c55e, 1);
        ty += 44;
        /* Battery (decorative) */
        vga_draw_text(px + 16, ty + 4, "Battery", C_MUTED(), 1);
        vga_draw_text(px + pw - 60, ty + 4, "100%", 0x22c55e, 1);
        ty += 44;
        /* Focus / notifications (decorative) */
        vga_draw_text(px + 16, ty + 4, "Do Not Disturb", C_MUTED(), 1);
        vga_draw_text(px + pw - 60, ty + 4, "Off", C_MUTED(), 1);
    }

    draw_cursor();
    vga_flush();
}

void desktop_handle_mouse(void) {
    if (!desktop_on) return;
    static int prev_left = 0;
    int left = mouse_left;
    int mx = mouse_x, my = mouse_y;

    /* dock hover grow handled in draw */

    /* dragging */
    for (int i=0;i<nwin;i++) {
        if (wins[i].dragging) {
            if (left) { wins[i].x = mx - wins[i].dox; wins[i].y = my - wins[i].doy; if (wins[i].y < MENUBAR_H) wins[i].y = MENUBAR_H; return; }
            else {
                /* snapping on release */
                Window *wn = &wins[i];
                if (wn->y <= MENUBAR_H + 8) {
                    /* maximize */
                    if (!wn->maximized) { wn->ox=wn->x; wn->oy=wn->y; wn->ow=wn->w; wn->oh=wn->h; }
                    wn->x=0; wn->y=MENUBAR_H; wn->w=W; wn->h=H-MENUBAR_H-DOCK_H-12; wn->maximized=1;
                } else if (wn->x <= 8) {
                    wn->maximized=0;
                    wn->x=0; wn->y=MENUBAR_H; wn->w=W/2; wn->h=H-MENUBAR_H-DOCK_H-12;
                } else if (wn->x + wn->w >= W - 8) {
                    wn->maximized=0;
                    wn->x=W/2; wn->y=MENUBAR_H; wn->w=W/2; wn->h=H-MENUBAR_H-DOCK_H-12;
                }
                wins[i].dragging = 0;
            }
        }
        if (wins[i].resizing) {
            if (left) {
                if (wins[i].resizing & 1) { int nw = mx - wins[i].x; if (nw < 140) nw = 140; wins[i].w = nw; }
                if (wins[i].resizing & 2) { int nh = my - wins[i].y; if (nh < 100) nh = 100; wins[i].h = nh; }
                return;
            } else { wins[i].resizing = 0; }
        }
    }

    /* click handling */
    if (left && !prev_left) {
        /* menubar menu button */
        if (my < MENUBAR_H && mx < 70) { menu_open = !menu_open; if (menu_open) menu_anim = 8; ctx_open = 0; spotlight_open = 0; cc_open = 0; prev_left = left; return; }
        /* spotlight trigger */
        if (my < MENUBAR_H && mx >= W-240 && mx < W-195) { spotlight_open = !spotlight_open; if (spotlight_open) { spotlight_len = 0; spotlight_buf[0]=0; cc_open=0; } prev_left = left; return; }
        /* control center trigger */
        if (my < MENUBAR_H && mx >= W-160 && mx < W-80) { cc_open = !cc_open; spotlight_open = 0; prev_left = left; return; }
        if (menu_open) {
            /* check menu items */
            int mmx=8, mmy=MENUBAR_H+2;
            if (mx>=mmx && mx<mmx+180 && my>=mmy && my<mmy+192) {
                int idx = (my - (mmy+4)) / 24;
                if (idx==0) { /* about */ for(int j=0;j<nwin;j++){ if(wins[j].app==1){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("About");} } }
                if (idx==1) { /* terminal */ for(int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Terminal");} } }
                if (idx==2) { /* files */ for(int j=0;j<nwin;j++){ if(wins[j].app==5){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Files");} } }
                if (idx==3) { /* sombra */ for(int j=0;j<nwin;j++){ if(wins[j].app==4){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Sombra");} } }
                if (idx==4) { desktop_set_theme(!desktop_get_theme()); desktop_toast(desktop_get_theme()?"Theme: light":"Theme: dark"); }
                if (idx==5) { desktop_shutdown(); }
                menu_open = 0;
                prev_left = left; return;
            }
            menu_open = 0;
        }
        /* context menu hit? */
        if (ctx_open) {
            if (mx>=ctx_x && mx<ctx_x+170 && my>=ctx_y && my<ctx_y+96) {
                int idx = (my - (ctx_y+4)) / 24;
                if (idx==0) { for(int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (idx==1) { for(int j=0;j<nwin;j++){ if(wins[j].app==2){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (idx==2) { desktop_set_theme(!desktop_theme); }
                ctx_open = 0;
                prev_left = left; return;
            }
            ctx_open = 0;
        }
        /* dock */
        int icons = 6;
        int slot = 72;
        int dw = icons*slot + 20;
        int ddx = (W-dw)/2; int ddy = H - DOCK_H - 6;
        for (int i=0;i<icons;i++) {
            int ix = ddx + 10 + i*slot; int iy = ddy + 10;
            if (mx>=ix-6 && mx<ix+slot-6 && my>=iy-6 && my<iy+DOCK_H) {
                if (i==0) { for(int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==1) { for(int j=0;j<nwin;j++){ if(wins[j].app==1){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==2) { for(int j=0;j<nwin;j++){ if(wins[j].app==2){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==3) { for(int j=0;j<nwin;j++){ if(wins[j].app==5){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==4) { /* trash: minimize all */ for(int j=0;j<nwin;j++) if(!wins[j].minimized) wins[j].min_anim=10; }
                if (i==5) { for(int j=0;j<nwin;j++){ if(wins[j].app==4){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                if (i==6) { for(int j=0;j<nwin;j++){ if(wins[j].app==6){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;focused_win=j; for(int k=0;k<nwin;k++) wins[k].focused=(k==j);} } }
                prev_left = left; return;
            }
        }
        /* windows */
        int hit = -1;
        for (int i=nwin-1;i>=0;i--) {
            if (!wins[i].visible || wins[i].minimized) continue;
            if (mx>=wins[i].x && my>=wins[i].y && mx<wins[i].x+wins[i].w && my<wins[i].y+wins[i].h) { hit=i; break; }
        }
        if (hit>=0) {
            /* bring to front */
            Window tmp = wins[hit];
            for (int k=hit;k<nwin-1;k++) wins[k]=wins[k+1];
            wins[nwin-1]=tmp;
            /* recompute focused_win index */
            focused_win = nwin-1;
            for (int j=0;j<nwin;j++) wins[j].focused = (j==focused_win);
            Window *wn = &wins[focused_win];
            int bx = wn->x + 10;
            int by = wn->y + (TITLE_H-BTN)/2;
            /* buttons */
            if (my < wn->y + TITLE_H) {
                if (mx>=bx && mx<bx+BTN && my>=by && my<by+BTN) { wn->close_anim = 10; prev_left=left; return; }
                if (mx>=bx+BTN+8 && mx<bx+BTN+8+BTN && my>=by && my<by+BTN) { wn->min_anim = 10; prev_left=left; return; }
                if (mx>=bx+2*(BTN+8) && mx<bx+2*(BTN+8)+BTN && my>=by && my<by+BTN) {
                    if (!wn->maximized) { wn->ox=wn->x; wn->oy=wn->y; wn->ow=wn->w; wn->oh=wn->h; wn->x=0; wn->y=MENUBAR_H; wn->w=W; wn->h=H-MENUBAR_H-DOCK_H-12; wn->maximized=1; }
                    else { wn->x=wn->ox; wn->y=wn->oy; wn->w=wn->ow; wn->h=wn->oh; wn->maximized=0; }
                    prev_left=left; return;
                }
                if (wn->app == 5 && my >= wn->y + TITLE_H) {
                    int base_y = wn->y + TITLE_H + 10 + 32;
                    int idx = (my - base_y) / 16;
                    if (idx >= 0) {
                        if (files_dir && files_dir != vfs_root() && idx == 0) {
                            files_dir = files_dir->parent ? files_dir->parent : vfs_root();
                            files_sel = 0;
                            files_content[0] = 0;
                        } else {
                            int off = (files_dir && files_dir != vfs_root()) ? 1 : 0;
                            int i = idx - off;
                            if (i >= 0) {
                                struct vfs_node *c = files_dir ? files_dir->child : 0;
                                while (c && i > 0) { c = c->next; i--; }
                                if (c) {
                                    if (c->type == 1) {
                                        files_dir = c;
                                        files_sel = 0;
                                        files_content[0] = 0;
                                    } else {
                                        files_sel = c;
                                        size_t p = 0;
                                        int bi = 0;
                                        files_content[0] = 0;
                                        for (;;) {
                                            char tmp[128];
                                            size_t pp = p;
                                            int rr = vfs_file_read(c, tmp, 127, &pp);
                                            if (rr <= 0) break;
                                            tmp[rr] = 0;
                                            for (int k = 0; k < rr && bi < 511; k++) files_content[bi++] = tmp[k];
                                            p = pp;
                                        }
                                        files_content[bi] = 0;
                                    }
                                }
                            }
                        }
                    }
                    prev_left = left; return;
                }
                wn->dragging = 1; wn->dox = mx - wn->x; wn->doy = my - wn->y;
            } else {
                int onR = (mx >= wn->x + wn->w - 8) && (mx < wn->x + wn->w + 4) && (my >= wn->y + 4) && (my < wn->y + wn->h - 4);
                int onB = (my >= wn->y + wn->h - 8) && (my < wn->y + wn->h + 4) && (mx >= wn->x + 4) && (mx < wn->x + wn->w - 4);
                int onC = (mx >= wn->x + wn->w - 10) && (my >= wn->y + wn->h - 10);
                if (onC) { wn->resizing = 3; }
                else if (onR || onB) { wn->resizing = (onR?1:0)|(onB?2:0); }
            }
            prev_left = left; return;
        }
        /* desktop icons */
        int ix = 24, iy = MENUBAR_H + 24;
        if (mx >= ix && mx < ix+64 && my >= iy && my < iy+80) {
            for (int j=0;j<nwin;j++){ if(wins[j].app==5){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Files");} }
            prev_left = left; return;
        }
        if (mx >= ix && mx < ix+64 && my >= iy+96 && my < iy+96+80) {
            for (int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Terminal");} }
            prev_left = left; return;
        }
        /* desktop background click: context menu */
        ctx_open = 1; ctx_x = mx; ctx_y = my;
        if (ctx_x + 170 > W) ctx_x = W - 180;
        if (ctx_y + 96 > H) ctx_y = H - 100;
        menu_open = 0;
    }
    /* double click detection: open app on icon? (desktop has none) */
    prev_left = left;
}

void desktop_handle_key(int c) {
    if (!desktop_on) return;
    if (spotlight_open) {
        if (c == 27) { spotlight_open = 0; return; }
        if (c == '\r' || c == '\n') {
            /* launch first matching app */
            const char *apps[] = {"Terminal", "About", "Activity", "Files", "Sombra", "Browser"};
            int appids[] = {0, 1, 2, 5, 4, 6};
            for (int i = 0; i < 6; i++) {
                int match = 1;
                if (spotlight_len > 0) {
                    match = 0; int j=0,k=0;
                    while (apps[i][j] && spotlight_buf[k]) {
                        char a=apps[i][j]; if (a>='A'&&a<='Z') a+=32;
                        char b=spotlight_buf[k]; if (b>='A'&&b<='Z') b+=32;
                        if (a==b) k++;
                        j++;
                        if (k==spotlight_len){match=1;break;}
                    }
                    if (k!=spotlight_len) match=0;
                }
                if (match) {
                    int target_app = appids[i];
                    for (int w=0; w<nwin; w++) {
                        if (wins[w].app == target_app) {
                            wins[w].visible=1; wins[w].minimized=0; wins[w].restore_anim=10;
                            desktop_focus(w);
                            desktop_toast(apps[i]);
                        }
                    }
                    break;
                }
            }
            spotlight_open = 0;
            return;
        }
        if (c == '\b') {
            if (spotlight_len > 0) { spotlight_len--; spotlight_buf[spotlight_len]=0; }
            return;
        }
        if (c >= 32 && c < 127 && spotlight_len < 62) {
            spotlight_buf[spotlight_len++] = (char)c;
            spotlight_buf[spotlight_len] = 0;
        }
        return;
    }
    if (cc_open) {
        if (c == 27) { cc_open = 0; return; }
        if (c == 't') { desktop_set_theme(!desktop_get_theme()); desktop_toast(desktop_get_theme()?"Theme: light":"Theme: dark"); }
        if (c == 'w') { current_wp = (current_wp + 1) % WP_COUNT; if (desktop_on) desktop_render(); }
        return;
    }
    if (c == 27) { menu_open = 0; ctx_open = 0; alttab_open = 0; sw_overlay_frames = 0; return; }
    if (c == KEY_F1 || c == KEY_ALT_TAB) {
        /* collect visible windows */
        int idxs[MAXW]; int n = 0;
        for (int i = 0; i < nwin; i++) if (wins[i].visible && !wins[i].minimized) idxs[n++] = i;
        if (n <= 1) return;
        alttab_sel = (alttab_sel + 1) % n;
        sw_overlay_sel = idxs[alttab_sel];
        sw_overlay_frames = 40;
        desktop_focus(sw_overlay_sel);
        desktop_toast(wins[focused_win].title);
        return;
    }
    if (c == KEY_F2) {
        spotlight_open = !spotlight_open;
        if (spotlight_open) { spotlight_len = 0; spotlight_buf[0] = 0; cc_open = 0; menu_open = 0; }
        return;
    }
    if (focused_win>=0 && focused_win<nwin && wins[focused_win].app==0) {
        if (c == '\r' || c == '\n') term_putc('\n');
        else if (c == '\b') term_putc('\b');
        else term_putc((char)c);
    }
    /* keyboard menu: 'm' toggles menu */
    if (c == 'm') { menu_open = !menu_open; if (menu_open) menu_anim = 8; ctx_open = 0; }
    if (c == 'l') { desktop_set_theme(1); }
    if (c == 'd') { desktop_set_theme(0); }
}

void desktop_term_putc(char c) { term_putc(c); }
void desktop_focus(int idx) {
    if (idx < 0 || idx >= nwin) return;
    if (idx == nwin-1) { focused_win = idx; for (int j=0;j<nwin;j++) wins[j].focused=(j==idx); return; }
    Window tmp = wins[idx];
    for (int k=idx;k<nwin-1;k++) wins[k]=wins[k+1];
    wins[nwin-1]=tmp;
    focused_win = nwin-1;
    for (int j=0;j<nwin;j++) wins[j].focused=(j==focused_win);
}

void desktop_toast(const char *msg) {
    if (!msg) return;
    int i=0; while (msg[i] && i<63) { toast_msg[i]=msg[i]; i++; } toast_msg[i]=0;
    toast_start = pit_ticks();
    toast_dur = 180; /* ~1.8s */
}

int desktop_fps(void) { return fps_current; }

void desktop_set_wallpaper(int n) {
    if (n < 0 || n >= WP_COUNT) return;
    current_wp = n;
    if (desktop_on) desktop_render();
}
int desktop_wallpaper(void) { return current_wp; }

void desktop_shutdown(void) { __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604)); for (;;) __asm__ volatile ("hlt"); }
void desktop_set_theme(int t) { desktop_theme = t ? 1 : 0; if (desktop_on) desktop_render(); }
int desktop_get_theme(void) { return desktop_theme; }
void desktop_draw(void) { desktop_render(); }
oh; wn->maximized=0; }
                    prev_left=left; return;
                }
                if (wn->app == 5 && my >= wn->y + TITLE_H) {
                    int base_y = wn->y + TITLE_H + 10 + 32;
                    int idx = (my - base_y) / 16;
                    if (idx >= 0) {
                        if (files_dir && files_dir != vfs_root() && idx == 0) {
                            files_dir = files_dir->parent ? files_dir->parent : vfs_root();
                            files_sel = 0;
                            files_content[0] = 0;
                        } else {
                            int off = (files_dir && files_dir != vfs_root()) ? 1 : 0;
                            int i = idx - off;
                            if (i >= 0) {
                                struct vfs_node *c = files_dir ? files_dir->child : 0;
                                while (c && i > 0) { c = c->next; i--; }
                                if (c) {
                                    if (c->type == 1) {
                                        files_dir = c;
                                        files_sel = 0;
                                        files_content[0] = 0;
                                    } else {
                                        files_sel = c;
                                        size_t p = 0;
                                        int bi = 0;
                                        files_content[0] = 0;
                                        for (;;) {
                                            char tmp[128];
                                            size_t pp = p;
                                            int rr = vfs_file_read(c, tmp, 127, &pp);
                                            if (rr <= 0) break;
                                            tmp[rr] = 0;
                                            for (int k = 0; k < rr && bi < 511; k++) files_content[bi++] = tmp[k];
                                            p = pp;
                                        }
                                        files_content[bi] = 0;
                                    }
                                }
                            }
                        }
                    }
                    prev_left = left; return;
                }
                wn->dragging = 1; wn->dox = mx - wn->x; wn->doy = my - wn->y;
            } else {
                int onR = (mx >= wn->x + wn->w - 8) && (mx < wn->x + wn->w + 4) && (my >= wn->y + 4) && (my < wn->y + wn->h - 4);
                int onB = (my >= wn->y + wn->h - 8) && (my < wn->y + wn->h + 4) && (mx >= wn->x + 4) && (mx < wn->x + wn->w - 4);
                int onC = (mx >= wn->x + wn->w - 10) && (my >= wn->y + wn->h - 10);
                if (onC) { wn->resizing = 3; }
                else if (onR || onB) { wn->resizing = (onR?1:0)|(onB?2:0); }
            }
            prev_left = left; return;
        }
        /* desktop icons */
        int ix = 24, iy = MENUBAR_H + 24;
        if (mx >= ix && mx < ix+64 && my >= iy && my < iy+80) {
            for (int j=0;j<nwin;j++){ if(wins[j].app==5){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Files");} }
            prev_left = left; return;
        }
        if (mx >= ix && mx < ix+64 && my >= iy+96 && my < iy+96+80) {
            for (int j=0;j<nwin;j++){ if(wins[j].app==0){wins[j].visible=1;wins[j].minimized=0;wins[j].restore_anim=10;desktop_focus(j); desktop_toast("Terminal");} }
            prev_left = left; return;
        }
        /* desktop background click: context menu */
        ctx_open = 1; ctx_x = mx; ctx_y = my;
        if (ctx_x + 170 > W) ctx_x = W - 180;
        if (ctx_y + 96 > H) ctx_y = H - 100;
        menu_open = 0;
    }
    /* double click detection: open app on icon? (desktop has none) */
    prev_left = left;
}

void desktop_handle_key(int c) {
    if (!desktop_on) return;
    if (spotlight_open) {
        if (c == 27) { spotlight_open = 0; return; }
        if (c == '\r' || c == '\n') {
            /* launch first matching app */
            const char *apps[] = {"Terminal", "About", "Activity", "Files", "Sombra", "Browser"};
            int appids[] = {0, 1, 2, 5, 4, 6};
            for (int i = 0; i < 6; i++) {
                int match = 1;
                if (spotlight_len > 0) {
                    match = 0; int j=0,k=0;
                    while (apps[i][j] && spotlight_buf[k]) {
                        char a=apps[i][j]; if (a>='A'&&a<='Z') a+=32;
                        char b=spotlight_buf[k]; if (b>='A'&&b<='Z') b+=32;
                        if (a==b) k++;
                        j++;
                        if (k==spotlight_len){match=1;break;}
                    }
                    if (k!=spotlight_len) match=0;
                }
                if (match) {
                    int target_app = appids[i];
                    for (int w=0; w<nwin; w++) {
                        if (wins[w].app == target_app) {
                            wins[w].visible=1; wins[w].minimized=0; wins[w].restore_anim=10;
                            desktop_focus(w);
                            desktop_toast(apps[i]);
                        }
                    }
                    break;
                }
            }
            spotlight_open = 0;
            return;
        }
        if (c == '\b') {
            if (spotlight_len > 0) { spotlight_len--; spotlight_buf[spotlight_len]=0; }
            return;
        }
        if (c >= 32 && c < 127 && spotlight_len < 62) {
            spotlight_buf[spotlight_len++] = (char)c;
            spotlight_buf[spotlight_len] = 0;
        }
        return;
    }
    if (cc_open) {
        if (c == 27) { cc_open = 0; return; }
        if (c == 't') { desktop_set_theme(!desktop_get_theme()); desktop_toast(desktop_get_theme()?"Theme: light":"Theme: dark"); }
        if (c == 'w') { current_wp = (current_wp + 1) % WP_COUNT; if (desktop_on) desktop_render(); }
        return;
    }
    if (c == 27) { menu_open = 0; ctx_open = 0; alttab_open = 0; sw_overlay_frames = 0; return; }
    if (c == KEY_F1 || c == KEY_ALT_TAB) {
        /* collect visible windows */
        int idxs[MAXW]; int n = 0;
        for (int i = 0; i < nwin; i++) if (wins[i].visible && !wins[i].minimized) idxs[n++] = i;
        if (n <= 1) return;
        alttab_sel = (alttab_sel + 1) % n;
        sw_overlay_sel = idxs[alttab_sel];
        sw_overlay_frames = 40;
        desktop_focus(sw_overlay_sel);
        desktop_toast(wins[focused_win].title);
        return;
    }
    if (c == KEY_F2) {
        spotlight_open = !spotlight_open;
        if (spotlight_open) { spotlight_len = 0; spotlight_buf[0] = 0; cc_open = 0; menu_open = 0; }
        return;
    }
    if (focused_win>=0 && focused_win<nwin && wins[focused_win].app==0) {
        if (c == '\r' || c == '\n') term_putc('\n');
        else if (c == '\b') term_putc('\b');
        else term_putc((char)c);
    }
    /* keyboard menu: 'm' toggles menu */
    if (c == 'm') { menu_open = !menu_open; if (menu_open) menu_anim = 8; ctx_open = 0; }
    if (c == 'l') { desktop_set_theme(1); }
    if (c == 'd') { desktop_set_theme(0); }
}

void desktop_term_putc(char c) { term_putc(c); }
void desktop_focus(int idx) {
    if (idx < 0 || idx >= nwin) return;
    if (idx == nwin-1) { focused_win = idx; for (int j=0;j<nwin;j++) wins[j].focused=(j==idx); return; }
    Window tmp = wins[idx];
    for (int k=idx;k<nwin-1;k++) wins[k]=wins[k+1];
    wins[nwin-1]=tmp;
    focused_win = nwin-1;
    for (int j=0;j<nwin;j++) wins[j].focused=(j==focused_win);
}

void desktop_toast(const char *msg) {
    if (!msg) return;
    int i=0; while (msg[i] && i<63) { toast_msg[i]=msg[i]; i++; } toast_msg[i]=0;
    toast_start = pit_ticks();
    toast_dur = 180; /* ~1.8s */
}

int desktop_fps(void) { return fps_current; }

void desktop_set_wallpaper(int n) {
    if (n < 0 || n >= WP_COUNT) return;
    current_wp = n;
    if (desktop_on) desktop_render();
}
int desktop_wallpaper(void) { return current_wp; }

void desktop_shutdown(void) { __asm__ volatile ("outw %0, %1" : : "a"((uint16_t)0x2000), "Nd"((uint16_t)0x604)); for (;;) __asm__ volatile ("hlt"); }
void desktop_set_theme(int t) { desktop_theme = t ? 1 : 0; if (desktop_on) desktop_render(); }
int desktop_get_theme(void) { return desktop_theme; }
void desktop_draw(void) { desktop_render(); }
